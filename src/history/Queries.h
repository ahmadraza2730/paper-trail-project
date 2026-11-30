#pragma once

#include <string>
#include "foundation/DynArray.h"
#include "history/CommitDag.h"

// History queries (spec Section 5.5): log, view <commit>, common <doc1> <doc2>.
//
// The commit DAG in one picture (the spec's pancake example):
//
//     c1 (root, depth 0)
//      |
//     c2 (depth 1)          <- recipes.txt and vegan.txt were forked here
//      |  \.
//     c4  c3 (depth 2)      <- c4 = head of recipes.txt, c3 = head of vegan.txt
//
// Every arrow points from a child to its parent(s). A save commit has one
// parent; a merge commit has two (parents[0] = the document it merged into,
// parents[1] = the one it merged in). The "first-parent chain" of a commit
// is what you get by always following parents[0]: it is the document's own
// line of history, ignoring what was merged in.
//
//   log     walks the first-parent chain from the head down to the root.
//   view    rebuilds the text at an older commit on that chain: walk up,
//           push every commit on a stack, then pop them oldest-first and
//           replay their ops on an empty text.
//   common  finds the lowest common ancestor (LCA) of two heads by stamping.

// Remembers which commits a traversal has reached, without ever clearing.
//
// The trick ("per-traversal stamp"): every traversal takes a new number from
// a counter, and writes it into stamp[commitId] for each commit it reaches.
// "Did this traversal reach commit x?" is just stamp[x] == thatNumber. Old
// numbers left behind by earlier traversals never match a new number, so
// the array never needs to be reset, and a traversal costs only the commits
// it actually reaches.
class AncestorStamps {
private:
    DynArray<int> stamp;  // stamp.get(commitId) = last traversal that reached it
    int counter;          // the last traversal number handed out

public:
    AncestorStamps();

    // Stamps start and every ancestor of it (through both parents) with a
    // new traversal number, using an explicit stack (iterative DFS).
    // Every commit it stamps is appended to reached. While it walks, any
    // commit that already carries the stamp `alsoSeen` is appended to common
    // (pass 0 to skip that). Returns the new traversal number.
    int stampAncestors(Commit* start, int idLimit, DynArray<Commit*>& reached, int alsoSeen,
                       DynArray<Commit*>& common);

    // A fresh traversal number, and stamping one commit with it by hand.
    int newTraversal();
    void mark(const Commit* commit, int traversal);

    // True if the traversal numbered `traversal` reached the commit.
    bool reachedBy(const Commit* commit, int traversal) const;
};

// The answer of an LCA query.
struct CommonAncestorResult {
    Commit* lca;                  // nullptr if the heads share no commit
    DynArray<Commit*> aheadA;     // reached from a but not from b, newest first
    DynArray<Commit*> aheadB;     // reached from b but not from a, newest first
};

// LCA of two heads (Section 5.5):
//   1. stamp every ancestor of a,
//   2. stamp every ancestor of b, noting the ones a already stamped
//      (those are the common ancestors),
//   3. the LCA is the common ancestor with the greatest depth; ties go to
//      the lowest CommitID.
// O(C) for the C commits reachable from the two heads.
void lowestCommonAncestor(AncestorStamps& stamps, const CommitDag& dag, Commit* a, Commit* b,
                          CommonAncestorResult& result);

// `log`: one line per commit on the first-parent chain, head first.
//   c5 t=15 depth 3 ops 2 merges c3 authors carol
//   c1 t=1 depth 0 root
void printLog(Commit* head);

// `view <commit>`: prints the text at that commit, or the error if the
// commit is not on head's first-parent chain. Returns false on an error.
bool printView(Commit* head, const std::string& commitName, const std::string& docName);

// `common <doc1> <doc2>`: prints the LCA and how far each side is ahead.
// Returns false (after printing the error) if the heads share no commit.
bool printCommon(AncestorStamps& stamps, const CommitDag& dag, Commit* headA,
                 const std::string& nameA, Commit* headB, const std::string& nameB);
