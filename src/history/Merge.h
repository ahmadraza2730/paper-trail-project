#pragma once

#include <string>
#include "common/Types.h"
#include "document/Document.h"
#include "foundation/DynArray.h"
#include "history/CommitDag.h"

// fork and merge.
//
// fork <doc> <new-name>
//   The new document starts with the source's saved text (same LineIDs) and
//   the same head commit. No commit is made; from here the two histories
//   grow apart and meet again at that shared commit.
//
// merge <incoming> into <current>   (a three-way merge by LineID)
//   1. base = the merge base: a common ancestor of the two heads that is not
//      an ancestor of any other common ancestor (see mergeBase).
//   2. Every LineID is looked at in three texts: base, current (ours) and
//      incoming (theirs). A side "changed" a line if it edited it (text or
//      author differs from base) or deleted it.
//        - only one side changed it        -> take that side
//        - both made the same change       -> take it
//        - both changed it differently     -> CONFLICT, current's side is kept
//        - a line new on one side only     -> keep it; incoming's new lines go
//                                             right after the line before them
//                                             in incoming (so at the same spot
//                                             they come before current's new
//                                             lines)
//   3. The result becomes a merge commit with parents (current head,
//      incoming head), and current's saved and working text.
//
// Like save, merge is two steps so the engine can run the link-graph check
// on plan.ops before anything changes:
//     MergePlan plan;
//     planMerge(incoming, current, dag, plan);
//     if (plan.status == MERGE_READY && graphs say ok) applyMerge(incoming, current, plan, tick);

enum MergeStatus {
    MERGE_READY = 0,        // plan.ops is ready for applyMerge
    MERGE_SAME_DOCUMENT,    // incoming and current are the same document
    MERGE_UNSAVED,          // current has staged edits: save or discard first
    MERGE_NO_COMMON,        // the heads share no commit (not related by fork)
    MERGE_UP_TO_DATE        // incoming's head is already in current's history
};

// A line both sides changed in different ways. Current's side was kept.
struct MergeConflict {
    int lineId;
    int baseNumber;            // its line number in the base text
    bool currentDeleted;       // current deleted it (and incoming edited it)
    bool incomingDeleted;      // incoming deleted it (and current edited it)
    std::string currentAuthor;
    std::string currentText;
    std::string incomingAuthor;
    std::string incomingText;
};

struct MergePlan {
    MergeStatus status;
    Commit* base;                       // the merge base (nullptr if none)
    DynArray<Op> ops;                   // changes to current's saved text
    DynArray<MergeConflict> conflicts;  // base lines first (base order), then new lines
};

// fork: a new Document for the new name. The caller owns it.
Document* forkDocument(Document& source, int newFileId);

// The merge base of two commits, or nullptr if they share no ancestor.
// Marks every ancestor of a, then of b; among the commits marked by both it
// picks the one with the largest ID. A child always has a larger ID than its
// parents, so that commit cannot be an ancestor of another common ancestor:
// it is a lowest common ancestor.
Commit* mergeBase(const CommitDag& dag, Commit* a, Commit* b);

// Works out the merge. Changes nothing.
void planMerge(Document& incoming, Document& current, CommitDag& dag, MergePlan& plan);

// Applies a MERGE_READY plan: current gets a two-parent commit. Returns it.
Commit* applyMerge(Document& incoming, Document& current, const MergePlan& plan, int tick);
