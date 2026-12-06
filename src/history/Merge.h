#pragma once

#include <string>
#include "common/Types.h"
#include "document/Document.h"
#include "foundation/DynArray.h"
#include "history/CommitDag.h"

// fork and merge (spec 5.5 and 5.6).
//
// fork <doc> <new-name>
//   The new document starts with the source's saved text (same LineIDs) and
//   the same head commit. No commit is made; from here the two histories
//   grow apart and meet again at that shared commit.
//
// merge <incoming> into <current>   (replay the incoming branch's ops)
//   1. Up to date: if incoming's head is already an ancestor of current's
//      head there is nothing to do. If the heads share no commit, refuse.
//   2. Incoming ops: walk incoming's first-parent chain until a commit that is
//      an ancestor of current's head. Those commits go on a stack and are
//      popped oldest-first; each commit's ops are read in order.
//   3. Touched set: walk current's first-parent chain until an ancestor of
//      incoming's head. Every LineID that an EditLine or DeleteLine there
//      touched goes in a hash map (with the delete's prevLineID).
//   4. Replay each incoming op on a working copy of current's text, using the
//      table in the spec (skip / apply / append with a note / conflict).
//      A conflict asks keep, take or abort; the answer is remembered per
//      LineID for the rest of this merge.
//   5. The ops actually applied (each recorded with the old text taken from
//      the working copy) become a merge commit with parents (current head,
//      incoming head).
//
// The engine runs it in two steps so it can check the line limit and the
// embed-cycle rule on plan.ops before anything changes:
//     MergePlan plan;
//     planMerge(incoming, current, dag, io, plan);   // asks the conflicts
//     if (plan.status == MERGE_READY && checks pass) applyMerge(incoming, current, plan, tick);

enum MergeStatus {
    MERGE_READY = 0,        // plan.ops is ready for applyMerge
    MERGE_SAME_DOCUMENT,    // incoming and current are the same document
    MERGE_UNSAVED,          // a document has staged edits: save or discard first
    MERGE_NO_COMMON,        // the heads share no commit (not related by fork)
    MERGE_UP_TO_DATE,       // incoming's head is already in current's history
    MERGE_ABORTED           // abort was answered at a conflict
};

// A conflict, as printed by the engine:
//   conflict on L<lineId> (<incoming op> vs <current's op>)
struct MergeConflict {
    int lineId = 0;
    bool currentDeleted = false;   // edit vs delete: current deleted the line
    bool incomingDeleted = false;  // delete vs edit: incoming deletes the line
    std::string currentAuthor;
    std::string currentText;       // the working copy's text at replay time
    std::string incomingAuthor;
    std::string incomingText;
    char answer = 0;               // 'k' keep, 't' take, 'a' abort
};

// How the merge talks to the console. Both are plain function pointers plus
// a context pointer (no virtual functions).
struct MergeIo {
    void* context = nullptr;
    // Shows the conflict and returns 'k', 't' or 'a'. nullptr = always keep.
    char (*askFn)(void* context, const MergeConflict& conflict) = nullptr;
    // An InsertLine whose anchor is gone was appended at the end. May be nullptr.
    void (*noteFn)(void* context, int lineId, int anchorLineId) = nullptr;
};

struct MergePlan {
    MergeStatus status = MERGE_READY;
    Commit* base = nullptr;             // the LCA (nullptr if none)
    DynArray<Op> ops;                   // the applied ops, in replay order
    DynArray<MergeConflict> conflicts;  // every conflict asked, in order
    int applied = 0;
    int skipped = 0;
    int kept = 0;
    int noted = 0;
    int lineCount = 0;                  // lines in the merged text
};

// fork: a new Document for the new name. The caller owns it.
Document* forkDocument(Document& source, int newFileId);

// A lowest common ancestor of two commits, or nullptr if they share none:
// among the commits that are ancestors of both, the greatest depth wins, ties
// going to the lowest CommitID (spec 5.5).
Commit* mergeBase(const CommitDag& dag, Commit* a, Commit* b);

// Works out the merge and asks every conflict through io. Changes no document.
void planMerge(Document& incoming, Document& current, CommitDag& dag, MergeIo& io,
               MergePlan& plan);

// Applies a MERGE_READY plan: current gets a two-parent commit. Returns it.
Commit* applyMerge(Document& incoming, Document& current, const MergePlan& plan, int tick);
