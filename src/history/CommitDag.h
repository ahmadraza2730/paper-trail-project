#pragma once

#include <string>
#include "common/Types.h"
#include "foundation/DynArray.h"
#include "filters/BloomFilter.h"

class DocText;

// The commit DAG: every saved version of every document.
//
// How it fits together:
//   1. `new` makes a root commit (no parents, no ops, empty text).
//   2. `save` makes a commit with one parent (the document's old head). Its
//      ops are the InsertLine / DeleteLine / EditLine changes from the parent.
//   3. `fork` makes no commit: the new document's head is the same commit as
//      the source's head, so the two documents share all their history.
//   4. `merge <incoming> into <current>` makes a commit with two parents:
//      parent 0 is current's old head, parent 1 is incoming's head. Its ops
//      are the changes from parent 0.
//   So a commit's text = its first parent's text with its ops replayed. The
//   first-parent chain always ends at a root, so any commit can be rebuilt.
//
// Commit IDs come from one global counter: c1, c2, c3, ... A parent is
// always made before its child, so a parent's ID is always smaller.
//
// Memory: commits are reference counted. A commit is referenced by every
// document whose head it is and by every commit that has it as a parent.
// When the count reaches 0 (for example after emptybin deletes the only
// document using that history) the commit is freed, and its parents lose one
// reference each, which can free them too.

struct Commit {
    int id;                 // 3 means "c3"
    int fileId;             // the document that made it (for a fork, the source)
    int tick;               // console tick when it was made
    int depth;              // 0 for a root, else 1 + the larger parent depth
    Commit* parents[2];     // parents[0] = first parent; nullptr if absent
    int parentCount;        // 0 = root, 1 = save, 2 = merge
    DynArray<Op> ops;       // changes from parents[0]
    BloomFilter* filter;    // every token the text has ever had on this branch
    int lineCount;          // lines in this commit's text
    int refs;               // documents + child commits holding this commit

    std::string name() const { return "c" + std::to_string(id); }
};

class CommitDag {
private:
    DynArray<Commit*> byId;  // byId.get(id) is commit id, or nullptr once freed
    int alive;
    Commit* make(int fileId, int tick);
    void destroy(Commit* commit);

public:
    CommitDag();
    ~CommitDag();
    CommitDag(const CommitDag&) = delete;
    CommitDag& operator=(const CommitDag&) = delete;

    // ---------- making commits (Document and Merge call these) ----------

    // A new empty document's first commit. refs starts at 0; the document
    // that takes it as its head calls retain.
    Commit* createRoot(int fileId, int tick);

    // A save (second == nullptr) or merge commit. Retains its parents.
    // The filter is a copy of first's (OR second's for a merge) plus the
    // tokens of every inserted or edited line in ops.
    Commit* createCommit(Commit* first, Commit* second, const DynArray<Op>& ops, int lineCount,
                         int fileId, int tick);

    void retain(Commit* commit);
    // Drops one reference. Frees the commit when none are left, then drops
    // one reference from each parent (an explicit stack, no recursion).
    void release(Commit* commit);

    // ---------- reading the DAG (for log, view, common, LCA) ----------

    // The commit with this ID, or nullptr if it never existed or was freed.
    Commit* find(int id) const;
    // Accepts "c3" (also "C3" and "3"). nullptr if malformed or not found.
    Commit* findByName(const std::string& name) const;

    // One more than the largest ID handed out (for arrays indexed by ID).
    int idLimit() const;
    int liveCount() const;

    // Rebuilds the full text of a commit by replaying its first-parent chain
    // from the root. out is cleared first.
    void materialize(Commit* commit, DocText& out) const;

    // marks.get(id) becomes true for commit and every ancestor of it
    // (parents of parents ...). marks is resized to idLimit(). BFS with a
    // ring queue over both parents.
    void markAncestors(Commit* commit, DynArray<bool>& marks) const;

    // True if ancestor == commit or ancestor is reachable from commit by
    // following parents.
    bool isAncestor(Commit* ancestor, Commit* commit) const;
};
