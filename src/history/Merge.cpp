#include "history/Merge.h"

using namespace std;

Document* forkDocument(Document& source, int newFileId) {
    return new Document(newFileId, source);
}

Commit* mergeBase(const CommitDag& dag, Commit* a, Commit* b) {
    DynArray<bool> fromA;
    DynArray<bool> fromB;
    dag.markAncestors(a, fromA);
    dag.markAncestors(b, fromB);
    for (int id = dag.idLimit() - 1; id > 0; id--) {
        if (fromA.get(id) && fromB.get(id)) {
            return dag.find(id);
        }
    }
    return nullptr;
}

static bool sameLine(AvlNode* x, AvlNode* y) {
    return x->text == y->text && x->author == y->author;
}

static void addConflict(MergePlan& plan, int lineId, int baseNumber, AvlNode* ours,
                        AvlNode* theirs) {
    MergeConflict c;
    c.lineId = lineId;
    c.baseNumber = baseNumber;
    c.currentDeleted = ours == nullptr;
    c.incomingDeleted = theirs == nullptr;
    if (ours != nullptr) {
        c.currentAuthor = ours->author;
        c.currentText = ours->text;
    }
    if (theirs != nullptr) {
        c.incomingAuthor = theirs->author;
        c.incomingText = theirs->text;
    }
    plan.conflicts.add(c);
}

void planMerge(Document& incoming, Document& current, CommitDag& dag, MergePlan& plan) {
    plan.ops.clear();
    plan.conflicts.clear();
    plan.base = nullptr;
    if (&incoming == &current || incoming.fileId() == current.fileId()) {
        plan.status = MERGE_SAME_DOCUMENT;
        return;
    }
    if (current.hasChanges()) {
        plan.status = MERGE_UNSAVED;
        return;
    }
    plan.base = mergeBase(dag, current.head(), incoming.head());
    if (plan.base == nullptr) {
        plan.status = MERGE_NO_COMMON;
        return;
    }
    if (plan.base == incoming.head()) {
        plan.status = MERGE_UP_TO_DATE;
        return;
    }

    DocText base;
    dag.materialize(plan.base, base);
    DocText& ours = current.savedText();
    DocText& theirs = incoming.savedText();
    DocText result(ours);

    //(1) lines that were in the base: who changed them?
    int baseCount = base.lineCount();
    for (int k = 1; k <= baseCount; k++) {
        AvlNode* b = base.at(k);
        AvlNode* o = ours.find(b->lineId);
        AvlNode* t = theirs.find(b->lineId);
        bool oursChanged = o == nullptr || !sameLine(o, b);
        bool theirsChanged = t == nullptr || !sameLine(t, b);
        if (!theirsChanged) {
            continue;  //result already holds current's version
        }
        if (!oursChanged) {
            //only incoming changed it: take incoming's version
            if (t == nullptr) {
                result.erase(b->lineId);
            } else {
                result.edit(b->lineId, t->author, t->text);
            }
            continue;
        }
        if (o == nullptr && t == nullptr) {
            continue;  //both deleted it
        }
        if (o != nullptr && t != nullptr && sameLine(o, t)) {
            continue;  //both made the same edit
        }
        addConflict(plan, b->lineId, k, o, t);  //current's version stays
    }

    //(2) lines that are new in incoming go after the line before them
    int previous = 0;
    int theirsCount = theirs.lineCount();
    for (int k = 1; k <= theirsCount; k++) {
        AvlNode* t = theirs.at(k);
        if (base.find(t->lineId) == nullptr) {
            AvlNode* o = ours.find(t->lineId);
            if (o == nullptr) {
                result.insertAfter(previous, t->lineId, t->author, t->text);
            } else if (!sameLine(o, t)) {
                addConflict(plan, t->lineId, 0, o, t);
            }
        }
        if (result.find(t->lineId) != nullptr) {
            previous = t->lineId;
        }
    }

    //(3) the ops that turn current's saved text into the result
    diffTexts(ours, result, plan.ops);
    plan.status = MERGE_READY;
}

Commit* applyMerge(Document& incoming, Document& current, const MergePlan& plan, int tick) {
    return current.commitOps(plan.ops, tick, incoming.head());
}
