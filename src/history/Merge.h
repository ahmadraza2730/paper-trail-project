#pragma once

#include <string>
#include "common/Types.h"
#include "document/Document.h"
#include "foundation/DynArray.h"
#include "history/CommitDag.h"

const int MERGE_READY = 0;
const int MERGE_SAME_DOCUMENT = 1;
const int MERGE_UNSAVED = 2;
const int MERGE_NO_COMMON = 3;
const int MERGE_UP_TO_DATE = 4;
const int MERGE_ABORTED = 5;

struct MergeConflict {
    int lineId = 0;
    bool currentDeleted = false;
    bool incomingDeleted = false;
    std::string currentAuthor;
    std::string currentText;
    std::string incomingAuthor;
    std::string incomingText;
    char answer = 0;
};

struct MergeIo {
    void* context = nullptr;
    char (*askFn)(void* context, const MergeConflict& conflict) = nullptr;
    void (*noteFn)(void* context, int lineId, int anchorLineId) = nullptr;
};

struct MergePlan {
    int status = MERGE_READY;
    Commit* base = nullptr;
    DynArray<Op> ops;
    DynArray<MergeConflict> conflicts;
    int applied = 0;
    int skipped = 0;
    int kept = 0;
    int noted = 0;
    int lineCount = 0;
};

Document* forkDocument(Document& source, int newFileId);

Commit* mergeBase(const CommitDag& dag, Commit* a, Commit* b);

void planMerge(Document& incoming, Document& current, CommitDag& dag, MergeIo& io,
               MergePlan& plan);

Commit* applyMerge(Document& incoming, Document& current, const MergePlan& plan, int tick);
