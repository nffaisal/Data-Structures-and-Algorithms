// =============================================================================
//  DEADLINE DOMINO  -  single-file console version
//  "One delay. A chain of consequences."
//
//  What it does
//    * Students keep academic tasks that DEPEND on each other
//      (Outline -> Draft -> Final Paper).
//    * Simulate a delay: which tasks move, which absorb it, which now miss
//      their deadline.
//    * Recommend which ready task to start next.
//    * Each user has an account. Data is saved to CSV files next to the
//      program, so you can log out, log in again later and carry on.
//      CSV files open directly in Excel.
//
//  Data structures (all hand-written, no vector / queue / map):
//    Vec        - growable array
//    IntQueue   - circular FIFO queue          (used by BFS and scheduling)
//    AdjList    - adjacency lists (linked)     (the dependency graph)
//    MaxHeap    - binary max-heap              (next-task ranking)
//
//  Build :  g++ -std=c++17 -Wall -Wextra deadline_domino.cpp -o domino
//  Run   :  ./domino          (Windows: domino.exe)
//
//  Files created in the folder you run it from:
//    users.csv            username,salt,password-hash (PBKDF2-SHA256)
//    tasks_<user>.csv     one file per user (tasks + dependencies)
//
//  DATES: you type real calendar dates as YYYY-MM-DD (e.g. 2026-12-15).
//  Internally every date is converted to a plain integer "day number"
//  (days since 1970-01-01), so all the graph / BFS / heap code still works
//  with simple integer arithmetic.  Numbers are turned back into
//  YYYY-MM-DD only when printed or saved.  "Today" is ALWAYS the computer's
//  date: it is read from the system clock every time the menu is shown, and the
//  user cannot change it.
// =============================================================================

#define _CRT_SECURE_NO_WARNINGS
#include <iostream>
#include <string>
#include <utility>
#include <cstdio>
#include <cstdlib>
#include <iomanip>
#include <ctime>
#include <windows.h>
#include <conio.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
using namespace std;


// Console colors and reusable layout helpers (Windows / Visual Studio).
void setColor(WORD color) {
    SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), color);
}

void resetColor() {
    setColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
}

void printLine(char symbol = '=', int width = 68) {
    setColor(FOREGROUND_BLUE | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    for (int i = 0; i < width; i++) cout << symbol;
    cout << endl;
    resetColor();
}

void printTitle(const string& title) {
    cout << endl;
    printLine('=');
    setColor(FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    cout << "                         " << title << endl;
    resetColor();
    printLine('=');
}

void printSuccess(const string& message) {
    setColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    cout << "  [SUCCESS] " << message << endl;
    resetColor();
}

void printError(const string& message) {
    setColor(FOREGROUND_RED | FOREGROUND_INTENSITY);
    cout << "  [!] " << message << endl;
    resetColor();
}

void printLogo() {
    // A compact banner that stays aligned in the Visual Studio console.
    const int width = 68;
    setColor(FOREGROUND_BLUE | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    cout << endl;
    cout << "  +";
    for (int i = 0; i < width - 2; i++) cout << "=";
    cout << "+" << endl;

    setColor(FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    cout << "  |" << string(width - 2, ' ') << "|" << endl;
    cout << "  |" << string(24, ' ') << "DEADLINE DOMINO" << string(width - 41, ' ') << "|" << endl;

    setColor(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    cout << "  |" << string(15, ' ') << "ONE DELAY. A CHAIN OF CONSEQUENCES." << string(width - 52, ' ') << "|" << endl;

    setColor(FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    cout << "  |" << string(width - 2, ' ') << "|" << endl;
    setColor(FOREGROUND_BLUE | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    cout << "  +";
    for (int i = 0; i < width - 2; i++) cout << "=";
    cout << "+" << endl;
    resetColor();
}

// -----------------------------------------------------------------------------
//  SECTION 0 - CALENDAR DATES  (YYYY-MM-DD  <->  integer day number)
//
//  A "day number" is the count of days since 1970-01-01 (the Unix epoch).
//  Once dates are plain integers, "deadline - today", "finish > deadline" and
//  "start + duration" are ordinary integer math, so the DSA code never has to
//  know about months, leap years or calendars.
//  The two conversion functions are the well-known days-from-civil algorithms
//  (H. Hinnant); they handle leap years exactly.
// -----------------------------------------------------------------------------
bool isLeapYear(int y) { return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0); }

int daysInMonth(int y, int m) {
    static const int days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && isLeapYear(y)) return 29;
    return days[m - 1];
}

// Calendar date -> day number (days since 1970-01-01)
int dateToDayNumber(int y, int m, int d) {
    y -= (m <= 2);
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;                                   // year of era   [0, 399]
    int doy = (153 * (m > 2 ? m - 3 : m + 9) + 2) / 5 + d - 1; // day of year   [0, 365]
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;           // day of era    [0, 146096]
    return era * 146097 + doe - 719468;
}

// Day number -> calendar date
void dayNumberToDate(int z, int& y, int& m, int& d) {
    z += 719468;
    int era = (z >= 0 ? z : z - 146096) / 146097;
    int doe = z - era * 146097;
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153;
    d = doy - (153 * mp + 2) / 5 + 1;
    m = (mp < 10) ? mp + 3 : mp - 9;
    y = yoe + era * 400 + (m <= 2);
}

// Day number -> "YYYY-MM-DD"
string formatDate(int dayNumber) {
    int y, m, d;
    dayNumberToDate(dayNumber, y, m, d);
    char buf[16];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", y, m, d);
    return string(buf);
}

// Strict parser for "YYYY-MM-DD". Returns false (and leaves 'dayNumber'
// untouched) for wrong format, impossible dates such as 2026-02-30, or
// years outside 2000-2100.
bool parseDate(const string& s, int& dayNumber) {
    if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) continue;
        if (s[i] < '0' || s[i] > '9') return false;
    }
    int y = atoi(s.substr(0, 4).c_str());
    int m = atoi(s.substr(5, 2).c_str());
    int d = atoi(s.substr(8, 2).c_str());
    if (y < 2000 || y > 2100) return false;
    if (m < 1 || m > 12) return false;
    if (d < 1 || d > daysInMonth(y, m)) return false;
    dayNumber = dateToDayNumber(y, m, d);
    return true;
}

// The computer's current date as a day number
int systemToday() {
    time_t now = time(nullptr);
    tm local = *localtime(&now);
    return dateToDayNumber(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

// -----------------------------------------------------------------------------
//  SECTION 1 - RESULT CODES
//  Every operation that can fail returns one of these instead of crashing.
// -----------------------------------------------------------------------------
enum Result {
    OK = 0,
    ERR_BAD_ID,          // task does not exist
    ERR_BAD_VALUE,       // number out of range (duration, importance, days...)
    ERR_SELF,            // a task cannot depend on itself
    ERR_DUPLICATE,       // same dependency / same title already exists
    ERR_CYCLE,           // dependency would create a circular chain
    ERR_ALREADY_DONE,    // task is already completed
    ERR_PREREQ_PENDING,  // a prerequisite is not finished yet
    ERR_NO_LINK          // that dependency does not exist
};

// Human-readable text for each result code
const char* describe(Result r) {
    switch (r) {
    case OK:                 return "OK";
    case ERR_BAD_ID:         return "No such task.";
    case ERR_BAD_VALUE:      return "Invalid number.";
    case ERR_SELF:           return "A task cannot depend on itself.";
    case ERR_DUPLICATE:      return "That already exists.";
    case ERR_CYCLE:          return "Rejected: that would create a circular dependency.";
    case ERR_ALREADY_DONE:   return "That task is already completed.";
    case ERR_PREREQ_PENDING: return "A prerequisite is not finished yet.";
    case ERR_NO_LINK:        return "That dependency does not exist.";
    }
    return "?";
}

// -----------------------------------------------------------------------------
//  SECTION 2 - OWN DATA STRUCTURES
// -----------------------------------------------------------------------------

// ---- Vec : growable array (our own vector) ------------------------------
// Capacity doubles when full, so push_back is O(1) amortised.
template <typename T>
class Vec {
    T* a_;          // the storage
    int n_, cap_;   // elements used / space available

    void grow(int want) {
        int nc = (cap_ == 0) ? 4 : cap_ * 2;
        while (nc < want) nc *= 2;
        T* b = new T[nc];
        for (int i = 0; i < n_; i++) b[i] = move(a_[i]);
        delete[] a_;
        a_ = b;
        cap_ = nc;
    }
public:
    Vec() : a_(nullptr), n_(0), cap_(0) {}
    ~Vec() { delete[] a_; }
    Vec(const Vec&) = delete;                 // no accidental copies
    Vec& operator=(const Vec&) = delete;
    Vec(Vec&& o) noexcept : a_(o.a_), n_(o.n_), cap_(o.cap_) { o.a_ = nullptr; o.n_ = o.cap_ = 0; }
    Vec& operator=(Vec&& o) noexcept {
        if (this != &o) { delete[] a_; a_ = o.a_; n_ = o.n_; cap_ = o.cap_; o.a_ = nullptr; o.n_ = o.cap_ = 0; }
        return *this;
    }
    void push_back(const T& x) { if (n_ == cap_) grow(n_ + 1); a_[n_++] = x; }
    void pop_back() { n_--; }
    void assign(int n, const T& v) {          // make n copies of v
        n_ = 0;
        if (n > cap_) grow(n);
        for (int i = 0; i < n; i++) a_[i] = v;
        n_ = n;
    }
    T& operator[](int i) { return a_[i]; }
    const T& operator[](int i) const { return a_[i]; }
    int size() const { return n_; }
    bool empty() const { return n_ == 0; }
};

// ---- IntQueue : circular FIFO queue of ints ----------------------------------
// push() adds at the rear, pop() removes from the front. Both O(1).
class IntQueue {
    int* a_;
    int cap_, head_, size_;
    void grow() {                              // double the buffer, keep order
        int* b = new int[cap_ * 2];
        for (int i = 0; i < size_; i++) b[i] = a_[(head_ + i) % cap_];
        delete[] a_;
        a_ = b; cap_ *= 2; head_ = 0;
    }
public:
    IntQueue() : a_(new int[8]), cap_(8), head_(0), size_(0) {}
    ~IntQueue() { delete[] a_; }
    IntQueue(const IntQueue&) = delete;
    IntQueue& operator=(const IntQueue&) = delete;
    void push(int x) { if (size_ == cap_) grow(); a_[(head_ + size_) % cap_] = x; size_++; }
    int pop() { int x = a_[head_]; head_ = (head_ + 1) % cap_; size_--; return x; }   // check !empty() first
    bool empty() const { return size_ == 0; }
    int size() const { return size_; }
    int at(int i) const { return a_[(head_ + i) % cap_]; }   // i-th item from the front (for traces)
};

// ---- AdjList : adjacency lists made of linked nodes ---------------------------
// list[u] holds every task v that has an edge u -> v.
struct EdgeNode { int to; EdgeNode* next; };

class AdjList {
    Vec<EdgeNode*> head_, tail_;   // first / last node of each task's list
public:
    ~AdjList() {                   // free every node
        for (int u = 0; u < head_.size(); u++) {
            EdgeNode* e = head_[u];
            while (e) { EdgeNode* nx = e->next; delete e; e = nx; }
        }
    }
    void addVertex() { head_.push_back(nullptr); tail_.push_back(nullptr); }
    void addEdge(int u, int v) {   // O(1): append at the tail, so order = insertion order
        EdgeNode* e = new EdgeNode{ v, nullptr };
        if (tail_[u]) tail_[u]->next = e; else head_[u] = e;
        tail_[u] = e;
    }
    // Remove the edge u -> v if it exists. Walk the list with a pointer to the PREVIOUS
    // node, so the list can be re-linked around the node being deleted. If the deleted
    // node was the last one, tail_[u] must step back to the previous node. O(deg(u)).
    bool removeEdge(int u, int v) {
        EdgeNode* prev = nullptr;
        for (EdgeNode* e = head_[u]; e; prev = e, e = e->next) {
            if (e->to != v) continue;
            if (prev) prev->next = e->next; else head_[u] = e->next;   // bypass e
            if (tail_[u] == e) tail_[u] = prev;                         // e was the tail
            delete e;
            return true;
        }
        return false;
    }
    const EdgeNode* first(int u) const { return head_[u]; }
    bool hasEdge(int u, int v) const {
        for (const EdgeNode* e = head_[u]; e; e = e->next) if (e->to == v) return true;
        return false;
    }
    int degree(int u) const { int d = 0; for (const EdgeNode* e = head_[u]; e; e = e->next) d++; return d; }
};

// ---- MaxHeap : binary heap, best item on top -----------------------------------
struct HeapItem { int score; int deadline; int id; };

class MaxHeap {
    Vec<HeapItem> a_;
    // Is a "better" (more urgent) than b?  higher score, then earlier deadline, then lower id
    static bool better(const HeapItem& a, const HeapItem& b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.deadline != b.deadline) return a.deadline < b.deadline;
        return a.id < b.id;
    }
    void siftUp(int i) {                       // move a new item up until its parent is better
        while (i > 0) {
            int p = (i - 1) / 2;
            if (!better(a_[i], a_[p])) break;
            HeapItem t = a_[i]; a_[i] = a_[p]; a_[p] = t;
            i = p;
        }
    }
    void siftDown(int i) {                     // move an item down below its better child
        int n = a_.size();
        for (;;) {
            int l = 2 * i + 1, r = l + 1, best = i;
            if (l < n && better(a_[l], a_[best])) best = l;
            if (r < n && better(a_[r], a_[best])) best = r;
            if (best == i) break;
            HeapItem t = a_[i]; a_[i] = a_[best]; a_[best] = t;
            i = best;
        }
    }
public:
    void push(const HeapItem& x) { a_.push_back(x); siftUp(a_.size() - 1); }   // O(log k)
    HeapItem pop() {                                                            // O(log k)
        HeapItem top = a_[0];
        a_[0] = a_[a_.size() - 1];
        a_.pop_back();
        if (!a_.empty()) siftDown(0);
        return top;
    }
    bool empty() const { return a_.empty(); }
};

// -----------------------------------------------------------------------------
//  SECTION 3 - DATA RECORDS
// -----------------------------------------------------------------------------
struct Task {
    int id = 0;
    string title;
    int deadline = 0;     // day number (days since 1970-01-01) by which the task must be finished
    int duration = 1;     // days of work needed
    int importance = 1;   // 1 (low) .. 5 (high)
    bool done = false;
};

struct Schedule {         // earliest-start schedule, indexed by task id
    Vec<int> start, finish;
};

struct Impact {           // one line of a delay report
    int id = 0;
    int level = 0;            // BFS distance from the delayed task
    int oldFinish = 0, newFinish = 0;
    bool moved = false;       // true = date really changes; false = reachable but slack absorbs it
    bool newlyLate = false;   // was on time, now misses the deadline
};

struct DelayReport {
    Result code = OK;
    int movedCount = 0, absorbedCount = 0, newlyLateCount = 0;
    Vec<Impact> impacts;      // delayed task first, then BFS order
};

struct Recommendation { int id, score, importance, downstream, urgency; };

// -----------------------------------------------------------------------------
//  SECTION 4 - THE DEADLINE GRAPH (the core engine)
//  Edge  u -> v  means  "v needs u"  (u is a prerequisite of v).
// -----------------------------------------------------------------------------
class DeadlineGraph {
    Vec<Task> tasks_;     // tasks, indexed by id
    AdjList out_;         // out_[u] = tasks that depend on u
    AdjList in_;          // in_[v]  = prerequisites of v
    int today_;

    // Append a task to every structure (no validation here)
    int pushTask(const string& title, int deadline, int duration, int importance, bool done) {
        Task t;
        t.id = tasks_.size(); t.title = title; t.deadline = deadline;
        t.duration = duration; t.importance = importance; t.done = done;
        tasks_.push_back(t);
        out_.addVertex();
        in_.addVertex();
        return t.id;
    }
    // "[A,B,C]" text of a queue - used only by the BFS trace
    string queueStr(const IntQueue& q) const {
        string s = "[";
        for (int i = 0; i < q.size(); i++) { if (i) s += ","; s += tasks_[q.at(i)].title; }
        return s + "]";
    }

public:
    static const int ADD_INVALID = -1, ADD_DUPLICATE = -2;

    explicit DeadlineGraph(int today = 0) : today_(today) {}   // 0 = 1970-01-01; callers pass systemToday()
    DeadlineGraph(const DeadlineGraph&) = delete;
    DeadlineGraph& operator=(const DeadlineGraph&) = delete;

    // ---- simple accessors ----
    int taskCount() const { return tasks_.size(); }
    bool validId(int id) const { return id >= 0 && id < tasks_.size(); }
    const Task& task(int id) const { return tasks_[id]; }
    int today() const { return today_; }
    void setToday(int d) { today_ = d; }
    const AdjList& dependents() const { return out_; }
    const AdjList& prerequisites() const { return in_; }

    // O(V) linear search by title; returns -1 if not found
    int findByTitle(const string& title) const {
        for (int i = 0; i < tasks_.size(); i++) if (tasks_[i].title == title) return i;
        return -1;
    }

    // ---- OPERATION 1: add a task ---------------------------------------------
    // Returns the new id, ADD_INVALID (bad numbers / empty title) or ADD_DUPLICATE.
    int addTask(const string& title, int deadline, int duration, int importance) {
        if (title.empty() || deadline < today_ || duration < 1 || importance < 1 || importance > 5) return ADD_INVALID;
        if (findByTitle(title) != -1) return ADD_DUPLICATE;
        return pushTask(title, deadline, duration, importance, false);
    }

    // Used when loading a saved file: same checks, but allows done tasks and overdue deadlines
    int loadTask(const string& title, int deadline, int duration, int importance, bool done) {
        if (title.empty() || deadline < 0 || duration < 1 || importance < 1 || importance > 5) return ADD_INVALID;
        if (findByTitle(title) != -1) return ADD_DUPLICATE;
        return pushTask(title, deadline, duration, importance, done);
    }

    // ---- OPERATION 1b: edit a task in place ------------------------------------
    // A task's id is its position in tasks_, and both adjacency lists refer to tasks by
    // that id. So changing the title / deadline / duration / importance here never
    // touches the dependency graph: every link stays exactly as it was.
    // A deadline that was left unchanged is allowed to stay in the past (an overdue
    // task); a NEW deadline must not be before today.
    Result editTask(int id, const string& title, int deadline, int duration, int importance) {
        if (!validId(id)) return ERR_BAD_ID;
        if (title.empty() || duration < 1 || importance < 1 || importance > 5) return ERR_BAD_VALUE;
        Task& t = tasks_[id];
        if (deadline != t.deadline && deadline < today_) return ERR_BAD_VALUE;
        int other = findByTitle(title);
        if (other != -1 && other != id) return ERR_DUPLICATE;    // title used by a different task
        t.title = title; t.deadline = deadline; t.duration = duration; t.importance = importance;
        return OK;
    }

    // ---- OPERATION 2b: remove / replace a dependency ----------------------------
    // Removing an edge from a DAG can never create a loop, so no cycle check is needed.
    // Both lists are updated: out_[prereq] loses 'dependent' and in_[dependent] loses 'prereq'.
    Result removeDependency(int prereq, int dependent) {
        if (!validId(prereq) || !validId(dependent)) return ERR_BAD_ID;
        if (!out_.hasEdge(prereq, dependent)) return ERR_NO_LINK;
        out_.removeEdge(prereq, dependent);
        in_.removeEdge(dependent, prereq);
        return OK;
    }

    // Replace one dependency with another. The new link IS validated (cycle, duplicate,
    // pending prerequisite...). If it is rejected, the old link is put back, so a failed
    // replace never leaves the graph changed.
    Result replaceDependency(int oldPrereq, int oldDependent, int newPrereq, int newDependent) {
        Result r = removeDependency(oldPrereq, oldDependent);
        if (r != OK) return r;
        r = addDependency(newPrereq, newDependent);
        if (r != OK) {                                   // undo
            out_.addEdge(oldPrereq, oldDependent);
            in_.addEdge(oldDependent, oldPrereq);
        }
        return r;
    }

    // ---- BFS reachability with early exit: can we walk from 'from' to 'to'? ----
    bool reaches(int from, int to) const {
        if (from == to) return true;
        Vec<char> seen; seen.assign(tasks_.size(), 0);
        IntQueue q; q.push(from); seen[from] = 1;
        while (!q.empty()) {
            int u = q.pop();
            for (const EdgeNode* e = out_.first(u); e; e = e->next) {
                if (e->to == to) return true;
                if (!seen[e->to]) { seen[e->to] = 1; q.push(e->to); }
            }
        }
        return false;
    }

    // ---- OPERATION 2: "dependent needs prereq" -----------------------------------
    // Rejects bad ids, self-links, duplicates and anything that would form a cycle.
    Result addDependency(int prereq, int dependent) {
        if (!validId(prereq) || !validId(dependent)) return ERR_BAD_ID;
        if (prereq == dependent) return ERR_SELF;
        if (out_.hasEdge(prereq, dependent)) return ERR_DUPLICATE;
        if (tasks_[dependent].done && !tasks_[prereq].done) return ERR_PREREQ_PENDING;
        // If 'prereq' already depends (directly or not) on 'dependent', the new edge closes a loop
        if (reaches(dependent, prereq)) return ERR_CYCLE;
        out_.addEdge(prereq, dependent);
        in_.addEdge(dependent, prereq);
        return OK;
    }

    // A task is "ready" when it is pending and every prerequisite is done
    bool isEligible(int id) const {
        if (tasks_[id].done) return false;
        for (const EdgeNode* e = in_.first(id); e; e = e->next) if (!tasks_[e->to].done) return false;
        return true;
    }

    // ---- OPERATION 3: mark a task complete (only if it is ready) -------------------
    Result completeTask(int id) {
        if (!validId(id)) return ERR_BAD_ID;
        if (tasks_[id].done) return ERR_ALREADY_DONE;
        if (!isEligible(id)) return ERR_PREREQ_PENDING;
        tasks_[id].done = true;
        return OK;
    }

    // ---- BFS: every task that depends (directly or indirectly) on 'src' -----------
    // order = tasks in BFS order, level = their distance from src.
    // verbose = print the queue after each step (dry-trace mode).
    void downstream(int src, Vec<int>& order, Vec<int>& level, bool verbose = false) const {
        int n = tasks_.size();
        Vec<char> seen; seen.assign(n, 0);
        Vec<int> lv; lv.assign(n, 0);
        IntQueue q;
        q.push(src); seen[src] = 1;
        if (verbose) cout << "    start: queue=" << queueStr(q) << endl;
        while (!q.empty()) {
            int u = q.pop();                              // take the oldest discovered task
            string added;
            for (const EdgeNode* e = out_.first(u); e; e = e->next) {
                int v = e->to;
                if (!seen[v]) {                           // first time we reach v
                    seen[v] = 1; lv[v] = lv[u] + 1;
                    q.push(v); order.push_back(v); level.push_back(lv[v]);
                    added += (added.empty() ? "" : ",") + tasks_[v].title;
                }
            }
            if (verbose)
                cout << "    pop " << tasks_[u].title << " enqueue {" << added
                << "}  queue=" << queueStr(q) << endl;
        }
    }

    // ---- Earliest-start schedule in dependency order (Kahn's algorithm) -----------
    // delayedTask/delay: pretend that task starts 'delay' days late.
    // Completed tasks count as finished "today" and never hold anything up.
    // Layer of every task = length of the longest chain of prerequisites above it
    // (layer 0 = needs nothing). It is the same Kahn loop as computeSchedule(), but
    // instead of dates it records "my layer = 1 + the deepest layer among my prerequisites".
    // No two tasks in one layer depend on each other, because every edge goes down a layer.
    Vec<int> dependencyLevels() const {
        int n = tasks_.size();
        Vec<int> level; level.assign(n, 0);
        Vec<int> indeg; indeg.assign(n, 0);
        for (int v = 0; v < n; v++) indeg[v] = in_.degree(v);
        IntQueue q;
        for (int v = 0; v < n; v++) if (indeg[v] == 0) q.push(v);
        while (!q.empty()) {
            int u = q.pop();
            for (const EdgeNode* e = out_.first(u); e; e = e->next) {
                if (level[u] + 1 > level[e->to]) level[e->to] = level[u] + 1;
                if (--indeg[e->to] == 0) q.push(e->to);
            }
        }
        return level;
    }

    Schedule computeSchedule(int delayedTask = -1, int delay = 0) const {
        int n = tasks_.size();
        Schedule s;
        s.start.assign(n, today_);
        s.finish.assign(n, today_);
        Vec<int> indeg; indeg.assign(n, 0);               // unfinished-prerequisite counters
        for (int v = 0; v < n; v++) indeg[v] = in_.degree(v);
        IntQueue q;
        for (int v = 0; v < n; v++) if (indeg[v] == 0) q.push(v);
        while (!q.empty()) {
            int u = q.pop();
            if (tasks_[u].done) {
                s.start[u] = today_; s.finish[u] = today_;
            }
            else {
                int st = today_;                           // earliest start = latest prerequisite finish
                for (const EdgeNode* e = in_.first(u); e; e = e->next)
                    if (s.finish[e->to] > st) st = s.finish[e->to];
                if (u == delayedTask) st += delay;
                s.start[u] = st;
                s.finish[u] = st + tasks_[u].duration;
            }
            for (const EdgeNode* e = out_.first(u); e; e = e->next)   // release dependents
                if (--indeg[e->to] == 0) q.push(e->to);
        }
        return s;
    }

    // ---- OPERATION 4: the Domino Simulator ------------------------------------------
    // Compares the normal schedule with the delayed one for every task the delay can reach.
    DelayReport simulateDelay(int id, int days, bool verbose = false) const {
        DelayReport r;
        if (!validId(id)) { r.code = ERR_BAD_ID;       return r; }
        if (days < 1) { r.code = ERR_BAD_VALUE;    return r; }
        if (tasks_[id].done) { r.code = ERR_ALREADY_DONE; return r; }

        Schedule base = computeSchedule(-1, 0);
        Schedule after = computeSchedule(id, days);
        Vec<int> order, level;
        downstream(id, order, level, verbose);

        for (int k = -1; k < order.size(); k++) {          // k = -1 is the delayed task itself
            int t = (k < 0) ? id : order[k];
            Impact im;
            im.id = t;
            im.level = (k < 0) ? 0 : level[k];
            im.oldFinish = base.finish[t];
            im.newFinish = after.finish[t];
            im.moved = (im.newFinish != im.oldFinish);
            im.newlyLate = (im.oldFinish <= tasks_[t].deadline && im.newFinish > tasks_[t].deadline);
            if (im.moved) r.movedCount++; else r.absorbedCount++;
            if (im.newlyLate) r.newlyLateCount++;
            r.impacts.push_back(im);
        }
        return r;
    }

    // ---- OPERATION 5: rank the ready tasks with the heap -----------------------------
    // score   = 5*importance + 3*(tasks blocked downstream) + urgency
    // urgency = clamp(14 - slack, 0, 20),  slack = deadline - (today + duration)
    Vec<Recommendation> recommend() const {
        int n = tasks_.size();
        Vec<Recommendation> detail; detail.assign(n, Recommendation{ -1, 0, 0, 0, 0 });
        MaxHeap heap;
        for (int i = 0; i < n; i++) {
            if (!isEligible(i)) continue;
            Vec<int> order, level;
            downstream(i, order, level);                   // how many tasks wait on this one?
            int slack = tasks_[i].deadline - (today_ + tasks_[i].duration);
            int urgency = 14 - slack;
            if (urgency < 0) urgency = 0;
            if (urgency > 20) urgency = 20;
            Recommendation rc;
            rc.id = i; rc.importance = tasks_[i].importance; rc.downstream = order.size(); rc.urgency = urgency;
            rc.score = 5 * rc.importance + 3 * rc.downstream + rc.urgency;
            detail[i] = rc;
            heap.push(HeapItem{ rc.score, tasks_[i].deadline, i });
        }
        Vec<Recommendation> ranked;
        while (!heap.empty()) ranked.push_back(detail[heap.pop().id]);   // best first
        return ranked;
    }
};

// -----------------------------------------------------------------------------
//  SECTION 5 - PRINTING HELPERS
// -----------------------------------------------------------------------------
// -----------------------------------------------------------------------------
//  DEPENDENCY GRAPH VIEW (text drawing of the DAG)
//  Part A walks the graph with a depth-first traversal and draws it as a tree:
//  each arrow means "must be finished before". A task that has several prerequisites
//  is reachable by several paths, so after its first appearance it is marked
//  "(shown above)" instead of being drawn again.
//  Part B groups tasks into layers using the Kahn-style levels above.
// -----------------------------------------------------------------------------
void setStatusColor(const DeadlineGraph& g, int id) {
    if (g.task(id).done) setColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    else if (g.isEligible(id)) setColor(FOREGROUND_GREEN);
    else setColor(FOREGROUND_RED | FOREGROUND_INTENSITY);
}

const char* statusText(const DeadlineGraph& g, int id) {
    return g.task(id).done ? "DONE" : (g.isEligible(id) ? "READY" : "BLOCKED");
}

void printDepTree(const DeadlineGraph& g, int id, const string& prefix, bool isRoot, bool isLast,
                  Vec<char>& shown, int depth) {
    const Task& t = g.task(id);
    cout << "  " << prefix;
    if (!isRoot) cout << (isLast ? "\\--> " : "+--> ");
    bool again = shown[id] != 0;
    if (again) {
        cout << t.title << "  (shown above)" << endl;       // diamond: already drawn via another path
        return;
    }
    shown[id] = 1;
    setStatusColor(g, id);
    cout << t.title << "  [" << statusText(g, id) << ", due " << formatDate(t.deadline) << "]" << endl;
    resetColor();
    if (depth >= 40) return;                                  // safety limit for very long chains
    string childPrefix = prefix + (isRoot ? "" : (isLast ? "     " : "|    "));
    const EdgeNode* e = g.dependents().first(id);
    while (e) {
        const EdgeNode* nxt = e->next;
        printDepTree(g, e->to, childPrefix, false, nxt == nullptr, shown, depth + 1);
        e = nxt;
    }
}

void printDependencyGraph(const DeadlineGraph& g) {
    printTitle("DEPENDENCY GRAPH");
    int n = g.taskCount(), edges = 0;
    for (int v = 0; v < n; v++) edges += g.prerequisites().degree(v);
    Vec<int> level = g.dependencyLevels();
    int maxLevel = 0;
    for (int v = 0; v < n; v++) if (level[v] > maxLevel) maxLevel = level[v];
    cout << "  Tasks: " << n << "   Dependencies: " << edges
         << "   Longest chain: " << (maxLevel + 1) << " task(s)" << endl << endl;

    if (edges == 0) {
        cout << "  No dependencies yet. Use option 2 to connect tasks." << endl;
        return;
    }

    cout << "  A) Dependency tree  (an arrow means: must be finished BEFORE)" << endl;
    printLine('-', 68);
    Vec<char> shown; shown.assign(n, 0);
    for (int v = 0; v < n; v++) {                              // roots: tasks that need nothing but have dependents
        if (g.prerequisites().first(v) == nullptr && g.dependents().first(v) != nullptr)
            printDepTree(g, v, "", true, true, shown, 0);
    }
    string alone;                                              // tasks with no links at all
    for (int v = 0; v < n; v++)
        if (g.prerequisites().first(v) == nullptr && g.dependents().first(v) == nullptr)
            alone += (alone.empty() ? "" : ", ") + g.task(v).title;
    if (!alone.empty()) cout << "  Not linked to anything: " << alone << endl;
    printLine('-', 68);

    cout << endl << "  B) Layers  (layer 0 needs nothing; no task depends on another in its own layer)" << endl;
    printLine('-', 68);
    for (int L = 0; L <= maxLevel; L++) {
        cout << "  Layer " << L << ": ";
        bool first = true;
        for (int v = 0; v < n; v++) {
            if (level[v] != L) continue;
            if (!first) cout << ", ";
            first = false;
            setStatusColor(g, v);
            cout << g.task(v).title;
            resetColor();
        }
        cout << endl;
    }
    printLine('-', 68);
    cout << "  Colors: green = READY or DONE, red = BLOCKED" << endl;
}

void printSchedule(const DeadlineGraph& g) {
    Schedule s = g.computeSchedule();
    printTitle("TASKS AND DEADLINE SCHEDULE");
    cout << "  Today: " << formatDate(g.today()) << "\n\n";
    setColor(FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    cout << "  " << left << setw(4) << "ID" << setw(23) << "TASK" << setw(6) << "DAYS"
        << setw(12) << "DEADLINE" << setw(9) << "NEEDS" << setw(12) << "START"
        << setw(12) << "FINISH" << "STATUS" << endl;
    printLine('-', 86);
    resetColor();
    for (int i = 0; i < g.taskCount(); i++) {
        const Task& t = g.task(i);
        string needs;
        for (const EdgeNode* e = g.prerequisites().first(i); e; e = e->next)
            needs += (needs.empty() ? "" : ",") + to_string(e->to);
        if (needs.empty()) needs = "-";
        const char* status = t.done ? "DONE" : (g.isEligible(i) ? "READY" : "BLOCKED");
        if (t.done) setColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
        else if (g.isEligible(i)) setColor(FOREGROUND_GREEN);
        else setColor(FOREGROUND_RED | FOREGROUND_INTENSITY);
        cout << "  " << left << setw(4) << i << setw(23) << t.title << setw(6) << t.duration
            << setw(12) << formatDate(t.deadline) << setw(9) << needs << setw(12) << formatDate(s.start[i])
            << setw(12) << formatDate(s.finish[i]) << status << endl;
        resetColor();
    }
    printLine('-', 86);
}

void printReport(const DeadlineGraph& g, const DelayReport& r, int days) {
    if (r.code != OK) { printError(string("Cannot simulate: ") + describe(r.code)); return; }
    printTitle("DOMINO DELAY SIMULATION");
    cout << "  If '" << g.task(r.impacts[0].id).title << "' is delayed by "
        << days << " day(s):\n\n";
    cout << left << setw(23) << "task" << setw(6) << "level" << setw(26)
        << "finish" << "verdict" << endl;
    for (int k = 0; k < r.impacts.size(); k++) {
        const Impact& im = r.impacts[k];
        string fin = formatDate(im.oldFinish) + " -> " + formatDate(im.newFinish);
        cout << left << setw(23) << g.task(im.id).title << setw(6) << im.level
            << setw(26) << fin
            << (im.moved ? "MOVED" : "AT RISK only (slack absorbs the delay)")
            << (im.newlyLate ? "  ** now misses its deadline **" : "") << endl;
    }
    cout << "  Summary: " << r.movedCount << " moved, " << r.absorbedCount
        << " absorbed, " << r.newlyLateCount << " newly late" << endl;
}

void printRecommendations(const DeadlineGraph& g, const Vec<Recommendation>& v) {
    printTitle("YOUR NEXT BEST TASKS");
    if (v.empty()) { cout << "  Nothing is ready to work on yet. Complete the required tasks first." << endl; return; }
    setColor(FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY);
    cout << "  " << left << setw(6) << "RANK" << setw(23) << "TASK" << setw(8) << "SCORE"
        << setw(13) << "IMPORTANCE" << setw(10) << "BLOCKS" << "URGENCY" << endl;
    printLine('-', 70);
    resetColor();
    for (int i = 0; i < v.size(); i++) {
        if (i == 0) setColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
        cout << "  " << left << setw(6) << i + 1 << setw(23) << g.task(v[i].id).title
            << setw(8) << v[i].score << setw(13) << v[i].importance
            << setw(10) << v[i].downstream << v[i].urgency << endl;
        resetColor();
    }
    printLine('-', 70);
}

// -----------------------------------------------------------------------------
//  SECTION 6 - SAVING AND LOADING (CSV files, openable in Excel)
//
//  users.csv            username,salt,PBKDF2-SHA256-hash
//  tasks_<user>.csv     TASK,id,title,deadline(YYYY-MM-DD),duration,importance,done
//                       DEP,prerequisite_id,dependent_id
//  Titles may not contain commas (so the CSV stays simple).
// -----------------------------------------------------------------------------

// Password security: PBKDF2-HMAC-SHA256 with a random 16-byte salt.
// The file stores username,salt,hash. The original simple hash is retained
// only to let existing accounts log in once and automatically upgrade.
const ULONG PASSWORD_ITERATIONS = 200000;
const int SALT_SIZE = 16;
const int HASH_SIZE = 32;

string bytesToHex(const unsigned char* bytes, int length) {
    const char* digits = "0123456789abcdef";
    string result;
    for (int i = 0; i < length; i++) {
        result += digits[(bytes[i] >> 4) & 0x0F];
        result += digits[bytes[i] & 0x0F];
    }
    return result;
}

bool hexToBytes(const string& hex, unsigned char* output, int length) {
    if (hex.size() != (size_t)(length * 2)) return false;
    for (int i = 0; i < length; i++) {
        unsigned int value = 0;
        string part = hex.substr(i * 2, 2);
        char* end = nullptr;
        value = strtoul(part.c_str(), &end, 16);
        if (end == nullptr || *end != '\0') return false;
        output[i] = (unsigned char)value;
    }
    return true;
}

bool createPasswordHash(const string& password, string& saltHex, string& hashHex) {
    unsigned char salt[SALT_SIZE];
    unsigned char derived[HASH_SIZE];

    if (BCryptGenRandom(NULL, salt, SALT_SIZE, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
        return false;

    BCRYPT_ALG_HANDLE algorithm = NULL;
    NTSTATUS status = BCryptOpenAlgorithmProvider(
        &algorithm, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (status < 0) return false;

    status = BCryptDeriveKeyPBKDF2(
        algorithm,
        (PUCHAR)password.data(), (ULONG)password.size(),
        salt, SALT_SIZE,
        PASSWORD_ITERATIONS,
        derived, HASH_SIZE, 0);

    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (status < 0) return false;

    saltHex = bytesToHex(salt, SALT_SIZE);
    hashHex = bytesToHex(derived, HASH_SIZE);
    SecureZeroMemory(derived, sizeof(derived));
    return true;
}

bool verifyPassword(const string& password, const string& saltHex, const string& hashHex) {
    unsigned char salt[SALT_SIZE];
    unsigned char expected[HASH_SIZE];
    unsigned char actual[HASH_SIZE];
    if (!hexToBytes(saltHex, salt, SALT_SIZE) || !hexToBytes(hashHex, expected, HASH_SIZE))
        return false;

    BCRYPT_ALG_HANDLE algorithm = NULL;
    NTSTATUS status = BCryptOpenAlgorithmProvider(
        &algorithm, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (status < 0) return false;

    status = BCryptDeriveKeyPBKDF2(
        algorithm,
        (PUCHAR)password.data(), (ULONG)password.size(),
        salt, SALT_SIZE,
        PASSWORD_ITERATIONS,
        actual, HASH_SIZE, 0);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (status < 0) return false;

    // Compare every byte rather than stopping at the first mismatch.
    unsigned char difference = 0;
    for (int i = 0; i < HASH_SIZE; i++) difference |= (unsigned char)(actual[i] ^ expected[i]);
    SecureZeroMemory(actual, sizeof(actual));
    SecureZeroMemory(expected, sizeof(expected));
    return difference == 0;
}

// Old accounts used this weak hash. It is used only for one-time migration.
unsigned long legacyHashPassword(const string& password) {
    unsigned long h = 5381;
    for (size_t i = 0; i < password.size(); i++) h = h * 33 + (unsigned char)password[i];
    return h;
}

struct UserRecord {
    string username;
    string salt;
    string hash;
    unsigned long oldHash = 0;
    bool legacy = false;
};

// Split one CSV line at commas into up to 'maxParts' pieces. Returns the piece count.
int splitCsv(const string& line, string* parts, int maxParts) {
    int n = 0;
    size_t start = 0;
    while (n < maxParts) {
        size_t comma = line.find(',', start);
        if (comma == string::npos) { parts[n++] = line.substr(start); break; }
        parts[n++] = line.substr(start, comma - start);
        start = comma + 1;
    }
    return n;
}

// Read one line from a FILE* into 'out' (without the newline). False at end of file.
bool readFileLine(FILE* f, string& out) {
    out.clear();
    int c;
    bool any = false;
    while ((c = fgetc(f)) != EOF) {
        any = true;
        if (c == '\n') break;
        if (c != '\r') out += (char)c;
    }
    return any;
}

// Is 's' a whole number? (optional leading minus, digits only)
bool isNumber(const string& s) {
    if (s.empty()) return false;
    size_t i = (s[0] == '-') ? 1 : 0;
    if (i == s.size() || s.size() - i > 9) return false;     // at most 9 digits: no overflow
    for (; i < s.size(); i++) if (s[i] < '0' || s[i] > '9') return false;
    return true;
}

string taskFileName(const string& user) { return "tasks_" + user + ".csv"; }

// Write the whole graph to disk. We write a temporary file first and then
// rename it, so a crash in the middle never destroys the previous save.
bool saveGraph(const DeadlineGraph& g, const string& user) {
    string path = taskFileName(user), tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "w");
    if (!f) return false;
    // (No TODAY row: "today" is always the computer's date when you log in.)
    for (int i = 0; i < g.taskCount(); i++) {
        const Task& t = g.task(i);
        fprintf(f, "TASK,%d,%s,%s,%d,%d,%d\n", t.id, t.title.c_str(), formatDate(t.deadline).c_str(), t.duration, t.importance, t.done ? 1 : 0);
    }
    for (int u = 0; u < g.taskCount(); u++)                    // one DEP row per edge
        for (const EdgeNode* e = g.dependents().first(u); e; e = e->next)
            fprintf(f, "DEP,%d,%d\n", u, e->to);
    bool ok = (fclose(f) == 0);
    if (!ok) return false;
    remove(path.c_str());                                      // needed on Windows, harmless elsewhere
    return rename(tmp.c_str(), path.c_str()) == 0;
}

// Load a user's file into an EMPTY graph. A missing file is fine (new user).
// Returns the number of lines that had to be skipped as damaged.
int loadGraph(DeadlineGraph& g, const string& user) {
    FILE* f = fopen(taskFileName(user).c_str(), "r");
    if (!f) return 0;
    int skipped = 0;
    string line, p[8];
    Vec<int> fileIdToId;        // ids in the file -> ids in memory (they match unless a line was skipped)
    while (readFileLine(f, line)) {
        if (line.empty()) continue;
        int n = splitCsv(line, p, 8);
        if (p[0] == "TODAY") {
            // Old save files stored a TODAY row. Ignored now: today is the computer's date.
        }
        else if (p[0] == "TASK" && n == 7 && isNumber(p[1]) && isNumber(p[4]) && isNumber(p[5]) && isNumber(p[6])) {
            int fid = atoi(p[1].c_str());
            if (fid < 0 || fid > 100000) { skipped++; continue; }
            int deadline;
            if (!parseDate(p[3], deadline)) {
                // Old save files stored the deadline as a small day number (0 = the day
                // the old program ran). Keep them usable: count it from today's date.
                if (!isNumber(p[3]) || atoi(p[3].c_str()) < 0) { skipped++; continue; }
                deadline = g.today() + atoi(p[3].c_str());
            }
            int id = g.loadTask(p[2], deadline, atoi(p[4].c_str()),
                atoi(p[5].c_str()), p[6] == "1");
            if (id < 0) { skipped++; continue; }
            while (fileIdToId.size() <= fid) fileIdToId.push_back(-1);
            fileIdToId[fid] = id;
        }
        else if (p[0] == "DEP" && n == 3 && isNumber(p[1]) && isNumber(p[2])) {
            int a = atoi(p[1].c_str()), b = atoi(p[2].c_str());
            if (a < 0 || b < 0 || a >= fileIdToId.size() || b >= fileIdToId.size() ||
                fileIdToId[a] < 0 || fileIdToId[b] < 0 || g.addDependency(fileIdToId[a], fileIdToId[b]) != OK)
                skipped++;
        }
        else {
            skipped++;
        }
    }
    fclose(f);
    return skipped;
}

// Read all account fields. New rows contain username,salt,hash.
// Old username,hash rows remain readable so existing accounts are not lost.
bool findUser(const string& name, UserRecord& record) {
    FILE* f = fopen("users.csv", "r");
    if (!f) return false;
    string line, parts[3];
    bool found = false;
    while (readFileLine(f, line)) {
        int count = splitCsv(line, parts, 3);
        if (count >= 2 && parts[0] == name) {
            record.username = name;
            if (count == 3) {
                record.salt = parts[1];
                record.hash = parts[2];
                record.legacy = false;
            }
            else {
                record.oldHash = strtoul(parts[1].c_str(), nullptr, 10);
                record.legacy = true;
            }
            found = true;
            break;
        }
    }
    fclose(f);
    return found;
}

bool addUser(const string& name, const string& salt, const string& hash) {
    FILE* f = fopen("users.csv", "a");
    if (!f) return false;
    fprintf(f, "%s,%s,%s\n", name.c_str(), salt.c_str(), hash.c_str());
    return fclose(f) == 0;
}

// Replace an old-format account row with its new salted password hash.
bool upgradeUser(const string& name, const string& salt, const string& hash) {
    FILE* input = fopen("users.csv", "r");
    if (!input) return false;
    FILE* output = fopen("users.tmp", "w");
    if (!output) { fclose(input); return false; }

    string line, parts[3];
    while (readFileLine(input, line)) {
        int count = splitCsv(line, parts, 3);
        if (count >= 2 && parts[0] == name)
            fprintf(output, "%s,%s,%s\n", name.c_str(), salt.c_str(), hash.c_str());
        else
            fprintf(output, "%s\n", line.c_str());
    }
    bool ok = fclose(input) == 0;
    if (fclose(output) != 0) ok = false;
    if (!ok) { remove("users.tmp"); return false; }
    remove("users.csv");
    return rename("users.tmp", "users.csv") == 0;
}

// -----------------------------------------------------------------------------
//  SECTION 7 - KEYBOARD INPUT HELPERS
// -----------------------------------------------------------------------------
bool inputClosed = false;     // set when the input stream ends (Ctrl+D / Ctrl+Z)

// Remove spaces at both ends
string trim(const string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    return s.substr(a, b - a);
}

// Show a prompt and read a whole line
string ask(const char* prompt) {
    cout << prompt;
    cout.flush();
    string line;
    if (!getline(cin, line)) { inputClosed = true; return ""; }
    return trim(line);
}


// Read a password without showing its characters. Asterisks are displayed.
// Press ESC to cancel the password entry and return to the previous menu.
string askPassword(const char* prompt, bool& cancelled) {
    cout << prompt;
    cout.flush();
    string password;
    cancelled = false;

    for (;;) {
        int key = _getch();
        if (key == 13) { // Enter
            cout << endl;
            return password;
        }
        if (key == 27) { // Escape
            cancelled = true;
            cout << endl;
            return "";
        }
        if (key == 8) { // Backspace
            if (!password.empty()) {
                password.pop_back();
                cout << "\b \b";
                cout.flush();
            }
        }
        else if (key >= 32 && key <= 126) {
            password += (char)key;
            cout << '*';
            cout.flush();
        }
    }
}

// Ask for a whole number in [lo, hi]; keeps asking until valid (or input closes)
int askInt(const char* prompt, int lo, int hi) {
    for (;;) {
        string s = ask(prompt);
        if (inputClosed) return lo;
        if (isNumber(s)) {
            int v = atoi(s.c_str());
            if (v >= lo && v <= hi) return v;
        }
        cout << "  Please enter a whole number from " << lo << " to " << hi << "." << endl;
    }
}

// Ask for a calendar date typed as YYYY-MM-DD. Keeps asking until the text is a real
// date that is not earlier than 'minDay' (pass 0 to allow any date). Returns a day number.
int askDate(const char* prompt, int minDay) {
    for (;;) {
        string s = ask(prompt);
        if (inputClosed) return minDay;
        int day;
        if (!parseDate(s, day)) {
            cout << "  Please type a real date as YYYY-MM-DD, for example 2026-12-15." << endl;
            continue;
        }
        if (day < minDay) {
            cout << "  That date is before " << formatDate(minDay) << ". Please choose a later date." << endl;
            continue;
        }
        return day;
    }
}

// Ask for yes/no
bool askYesNo(const char* prompt) {
    string s = ask(prompt);
    return !s.empty() && (s[0] == 'y' || s[0] == 'Y');
}

// A task can be chosen by its id number OR by its exact title. Returns -1 if not found.
int askTask(const DeadlineGraph& g, const char* prompt) {
    string s = ask(prompt);
    if (inputClosed || s.empty()) return -1;
    if (isNumber(s)) { int id = atoi(s.c_str()); if (g.validId(id)) return id; }
    int id = g.findByTitle(s);
    if (id < 0) cout << "  No task with that id or title." << endl;
    return id;
}

// Same as askInt, but pressing Enter keeps the current value (used when editing a task)
int askIntKeep(const char* prompt, int lo, int hi, int current) {
    for (;;) {
        string s = ask(prompt);
        if (inputClosed || s.empty()) return current;
        if (isNumber(s)) {
            int v = atoi(s.c_str());
            if (v >= lo && v <= hi) return v;
        }
        cout << "  Please enter a whole number from " << lo << " to " << hi
             << ", or press Enter to keep " << current << "." << endl;
    }
}

// Same as askDate, but pressing Enter keeps the current date
int askDateKeep(const char* prompt, int minDay, int current) {
    for (;;) {
        string s = ask(prompt);
        if (inputClosed || s.empty()) return current;
        int day;
        if (!parseDate(s, day)) {
            cout << "  Type a real date as YYYY-MM-DD (for example 2026-12-15), or press Enter to keep it." << endl;
            continue;
        }
        if (day < minDay) {
            cout << "  That date is before " << formatDate(minDay) << ". Choose a later date, or press Enter to keep the current one." << endl;
            continue;
        }
        return day;
    }
}

// Usernames: 1-20 letters, digits or underscores (also keeps file names safe)
bool validUsername(const string& s) {
    if (s.empty() || s.size() > 20) return false;
    for (size_t i = 0; i < s.size(); i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
    }
    return true;
}

// -----------------------------------------------------------------------------
//  SECTION 8 - MENUS
// -----------------------------------------------------------------------------

// Save after every change; tell the user if saving failed
void autosave(const DeadlineGraph& g, const string& user) {
    if (!saveGraph(g, user)) cout << "  WARNING: could not save your data to disk!" << endl;
}

// The menu a logged-in user sees. Returns when the user logs out.
void userSession(const string& user) {
    DeadlineGraph g(systemToday());          // today = the computer's date
    int skipped = loadGraph(g, user);
    printSuccess("Welcome, " + user + "! Loaded " + to_string(g.taskCount()) + " task(s).");
    if (skipped > 0) printError(to_string(skipped) + " damaged line(s) in your save file were skipped.");

    while (!inputClosed) {
        // "Today" always comes from the computer's clock. It is re-read every time the
        // menu is shown, so the date also moves on if the program is left open past midnight.
        g.setToday(systemToday());
        printTitle("YOUR DEADLINE WORKSPACE  |  " + user);
        cout << "  Today: " << formatDate(g.today()) << "  (from your computer's clock)" << endl << endl;
        setColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
        cout << "   [1]  Add a task" << endl;
        cout << "   [2]  Add a dependency" << endl;
        cout << "   [3]  Mark a task complete" << endl;
        cout << "   [4]  Simulate a delay (domino effect)" << endl;
        cout << "   [5]  Recommend what to work on next" << endl;
        cout << "   [6]  View tasks and schedule" << endl;
        cout << "   [7]  Edit a task" << endl;
        cout << "   [8]  Change or remove a dependency" << endl;
        cout << "   [9]  View dependency graph" << endl;
        cout << "   [10] Log out" << endl;
        resetColor();
        printLine('-');
        int choice = askInt("  Select an option (1-10): ", 1, 10);
        if (inputClosed) break;

        if (choice == 1) {
            string title = ask("  Task title (no commas): ");
            if (inputClosed) break;
            if (title.empty() || title.size() > 40 || title.find(',') != string::npos) {
                cout << "  Title must be 1-40 characters and contain no commas." << endl;
                continue;
            }
            int deadline = askDate("  Deadline (YYYY-MM-DD, not before today): ", g.today());
            int duration = askInt("  Days of work needed (1-365): ", 1, 365);
            int importance = askInt("  Importance 1 (low) to 5 (high): ", 1, 5);
            if (inputClosed) break;
            int id = g.addTask(title, deadline, duration, importance);
            if (id >= 0) { printSuccess("Added '" + title + "' as task " + to_string(id) + "."); autosave(g, user); }
            else if (id == DeadlineGraph::ADD_DUPLICATE) printError("A task with that title already exists.");
            else printError("Invalid values. The deadline cannot be before today (" + formatDate(g.today()) + ").");
        }
        else if (choice == 2) {
            if (g.taskCount() < 2) { cout << "  You need at least two tasks first." << endl; continue; }
            printSchedule(g);
            int a = askTask(g, "  Prerequisite (must be finished FIRST) - id or title: ");
            if (a < 0) continue;
            int b = askTask(g, "  Dependent (needs it) - id or title: ");
            if (b < 0) continue;
            Result r = g.addDependency(a, b);
            if (r == OK) { printSuccess("'" + g.task(b).title + "' now depends on '" + g.task(a).title + "'."); autosave(g, user); }
            else printError(describe(r));
        }
        else if (choice == 3) {
            if (g.taskCount() == 0) { cout << "  No tasks yet." << endl; continue; }
            printSchedule(g);
            int id = askTask(g, "  Task to complete - id or title: ");
            if (id < 0) continue;
            Result r = g.completeTask(id);
            if (r == OK) { printSuccess("Marked '" + g.task(id).title + "' as complete."); autosave(g, user); }
            else printError(describe(r));
        }
        else if (choice == 4) {
            if (g.taskCount() == 0) { cout << "  No tasks yet." << endl; continue; }
            printSchedule(g);
            int id = askTask(g, "  Which task will be late - id or title: ");
            if (id < 0) continue;
            int days = askInt("  How many days late (1-365): ", 1, 365);
            if (inputClosed) break;
            bool trace = askYesNo("  Show the BFS queue step by step? (y/n): ");
            if (trace) cout << "\n  BFS trace:" << endl;
            DelayReport rep = g.simulateDelay(id, days, trace);
            printReport(g, rep, days);
        }
        else if (choice == 5) printRecommendations(g, g.recommend());
        else if (choice == 6) {
            if (g.taskCount() == 0) cout << "  No tasks yet. Use option 1 to add one." << endl;
            else printSchedule(g);
        }
        else if (choice == 7) {
            if (g.taskCount() == 0) { cout << "  No tasks yet. Use option 1 to add one." << endl; continue; }
            printSchedule(g);
            int id = askTask(g, "  Task to edit - id or title: ");
            if (id < 0) continue;
            Task old = g.task(id);                       // copy of the current values
            cout << "\n  Editing '" << old.title << "'. Press Enter on any line to keep its current value.\n" << endl;

            string title = ask(("  Title [" + old.title + "]: ").c_str());
            if (inputClosed) break;
            if (title.empty()) title = old.title;
            if (title.size() > 40 || title.find(',') != string::npos) {
                cout << "  Title must be 1-40 characters and contain no commas." << endl;
                continue;
            }
            int deadline   = askDateKeep(("  Deadline [" + formatDate(old.deadline) + "] (YYYY-MM-DD, not before today): ").c_str(), g.today(), old.deadline);
            int duration   = askIntKeep(("  Days of work needed [" + to_string(old.duration) + "] (1-365): ").c_str(), 1, 365, old.duration);
            int importance = askIntKeep(("  Importance [" + to_string(old.importance) + "] (1-5): ").c_str(), 1, 5, old.importance);
            if (inputClosed) break;

            if (title == old.title && deadline == old.deadline && duration == old.duration && importance == old.importance) {
                cout << "  Nothing changed." << endl;
                continue;
            }
            Result r = g.editTask(id, title, deadline, duration, importance);
            if (r == OK) {
                printSuccess("Updated task " + to_string(id) + ".");
                if (title != old.title)             cout << "    title:      " << old.title << "  ->  " << title << endl;
                if (deadline != old.deadline)       cout << "    deadline:   " << formatDate(old.deadline) << "  ->  " << formatDate(deadline) << endl;
                if (duration != old.duration)       cout << "    days:       " << old.duration << "  ->  " << duration << endl;
                if (importance != old.importance)   cout << "    importance: " << old.importance << "  ->  " << importance << endl;
                autosave(g, user);
                cout << "\n  Your dependencies are unchanged. New schedule:" << endl;
                printSchedule(g);
            }
            else if (r == ERR_DUPLICATE) printError("Another task already uses that title.");
            else printError("Those values are not allowed (the new deadline cannot be before today).");
        }
        else if (choice == 8) {
            // Collect every dependency (one per edge of out_) so the user can pick one by number
            Vec<int> from, to;
            for (int u = 0; u < g.taskCount(); u++)
                for (const EdgeNode* e = g.dependents().first(u); e; e = e->next) { from.push_back(u); to.push_back(e->to); }
            if (from.empty()) { cout << "  There are no dependencies yet. Use option 2 to add one." << endl; continue; }

            printTitle("CHANGE A DEPENDENCY");
            cout << "  Current dependencies (the first task must be finished BEFORE the second):\n" << endl;
            for (int i = 0; i < from.size(); i++)
                cout << "   [" << (i + 1) << "]  " << g.task(from[i]).title << "  ->  " << g.task(to[i]).title << endl;
            cout << endl;
            int pick = askInt("  Which dependency (0 to cancel): ", 0, from.size());
            if (inputClosed || pick == 0) continue;
            int a = from[pick - 1], b = to[pick - 1];
            cout << "\n  Selected: " << g.task(a).title << "  ->  " << g.task(b).title << endl;
            cout << "   [1]  Remove it" << endl;
            cout << "   [2]  Replace it with a different dependency" << endl;
            cout << "   [0]  Cancel" << endl;
            int act = askInt("  Choose: ", 0, 2);
            if (inputClosed || act == 0) continue;

            if (act == 1) {
                Result r = g.removeDependency(a, b);
                if (r == OK) {
                    printSuccess("Removed: '" + g.task(b).title + "' no longer waits for '" + g.task(a).title + "'.");
                    autosave(g, user);
                    cout << "\n  New schedule:" << endl;
                    printSchedule(g);
                }
                else printError(describe(r));
            }
            else {
                int na = askTask(g, "  New prerequisite (must be finished FIRST) - id or title: ");
                if (na < 0) continue;
                int nb = askTask(g, "  New dependent (needs it) - id or title: ");
                if (nb < 0) continue;
                Result r = g.replaceDependency(a, b, na, nb);
                if (r == OK) {
                    printSuccess("Replaced with: '" + g.task(nb).title + "' now depends on '" + g.task(na).title + "'.");
                    autosave(g, user);
                    cout << "\n  New schedule:" << endl;
                    printSchedule(g);
                }
                else printError(string(describe(r)) + " Your old dependency was kept.");
            }
        }
        else if (choice == 9) {
            if (g.taskCount() == 0) cout << "  No tasks yet. Use option 1 to add one." << endl;
            else printDependencyGraph(g);
        }
        else {
            autosave(g, user);
            printSuccess("Your tasks have been saved. You are now logged out.");
            return;
        }
    }
    autosave(g, user);
}

// Clear password text from memory as soon as it is no longer needed.
void clearPassword(string& password) {
    if (!password.empty()) {
        SecureZeroMemory(&password[0], password.size());
        password.clear();
    }
}

// Create a new account. Enter 0 at the username prompt to go back.
void registerUser() {
    printTitle("CREATE YOUR ACCOUNT");
    cout << "  [0] Back to the main menu" << endl << endl;
    string name = ask("  Username: ");
    if (inputClosed || name == "0") return;
    if (!validUsername(name)) { printError("Username must be 1-20 letters, digits or underscores."); return; }

    UserRecord existing;
    if (findUser(name, existing)) { printError("That username is already taken."); return; }

    bool cancelled = false;
    string pw = askPassword("  Create password (minimum 8 characters): ", cancelled);
    if (cancelled) { cout << "  Returning to the main menu." << endl; return; }
    if (pw.size() < 8) {
        clearPassword(pw);
        printError("Use a password with at least 8 characters.");
        return;
    }

    string salt, hash;
    bool hashCreated = createPasswordHash(pw, salt, hash);
    clearPassword(pw);
    if (!hashCreated) {
        printError("Password security could not be initialized. Account was not created.");
        return;
    }
    if (addUser(name, salt, hash)) printSuccess("Account created securely. You can now log in.");
    else printError("Could not write users.csv. Check the project folder permissions.");
}

// Check credentials and open the user's saved session. Enter 0 to go back.
void loginUser() {
    printTitle("WELCOME BACK");
    cout << "  [0] Back to the main menu" << endl << endl;
    string name = ask("  Username: ");
    if (inputClosed || name == "0") return;

    bool cancelled = false;
    string pw = askPassword("  Password (characters are hidden): ", cancelled);
    if (cancelled) { cout << "  Login cancelled. Returning to the main menu." << endl; return; }

    UserRecord record;
    bool valid = validUsername(name) && findUser(name, record);
    if (valid && record.legacy) {
        // Preserve accounts made by the previous version, then upgrade them.
        valid = (record.oldHash == legacyHashPassword(pw));
        if (valid) {
            string salt, hash;
            if (createPasswordHash(pw, salt, hash)) {
                if (upgradeUser(name, salt, hash))
                    printSuccess("Your old account has been upgraded to secure password storage.");
                else
                    printError("Login succeeded, but the password record could not be upgraded.");
            }
        }
    }
    else if (valid) {
        valid = verifyPassword(pw, record.salt, record.hash);
    }

    clearPassword(pw);
    if (valid) {
        printSuccess("Login successful. Loading your workspace...");
        userSession(name);
    }
    else printError("Wrong username or password.");
}

// Main menu: users can log in, create an account, or exit.
int main() {
    printLogo();
    while (!inputClosed) {
        printTitle("MAIN MENU");
        setColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
        cout << "   [1]  Log in to your workspace" << endl;
        cout << "   [2]  Create a new account" << endl;
        cout << "   [3]  Exit Deadline Domino" << endl;
        resetColor();
        printLine('-');
        int choice = askInt("  Select an option (1-3): ", 1, 3);
        if (inputClosed || choice == 3) break;
        if (choice == 1) loginUser();
        else registerUser();
    }
    cout << endl;
    printLine('=');
    setColor(FOREGROUND_GREEN | FOREGROUND_INTENSITY);
    cout << "             Thank you for using DEADLINE DOMINO!" << endl;
    resetColor();
    printLine('=');
    return 0;
}