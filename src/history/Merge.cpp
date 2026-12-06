#include "history/Merge.h"
#include "foundation/HashMap.h"
#include "foundation/Stack.h"

using namespace std;

Document* forkDocument(Document& source, int newFileId) {
    return new Document(newFileId, source);
}

Commit* mergeBase(const CommitDag& dag, Commit* a, Commit* b) {
    DynArray<bool> fromA;
    DynArray<bool> fromB;
    dag.markAncestors(a, fromA);
    dag.markAncestors(b, fromB);
    Commit* best = nullptr;
    for (int id = 1; id < dag.idLimit(); id++) {
        if (fromA.get(id) && fromB.get(id)) {
            Commit* c = dag.find(id);
            //ids go up, so on equal depth the first one found (lowest id) stays
            if (best == nullptr || c->depth > best->depth) {
                best = c;
            }
        }
    }
    return best;
}

namespace {

// What current's own branch did to a line (the touched set).
struct Touch {
    bool edited = false;
    bool deleted = false;
    int prevLineId = 0;  // prevLineID of current's DeleteLine
};

// The replay state: the working copy plus the counters.
struct Replay {
    DocText work;
    HashMap<int, Touch> touched;
    HashMap<int, char> remembered;  // LineID -> 'k' or 't'
    MergeIo* io;
    MergePlan* plan;
    bool aborted = false;
};

int lastLineId(DocText& text) {
    if (text.lineCount() == 0) {
        return 0;
    }
    return text.at(text.lineCount())->lineId;
}

// The three ways an op changes the working copy. Each records the op it
// really applied, with the old text taken from the working copy.
void doInsert(Replay& r, int lineId, int anchor, const string& author, const string& text) {
    Op op;
    op.type = OP_INSERT;
    op.lineId = lineId;
    op.afterLineId = anchor;
    op.author = author;
    op.text = text;
    r.work.insertAfter(anchor, lineId, author, text);
    r.plan->ops.add(op);
    r.plan->applied++;
}

void doDelete(Replay& r, int lineId) {
    AvlNode* node = r.work.find(lineId);
    int n = r.work.numberOf(lineId);
    Op op;
    op.type = OP_DELETE;
    op.lineId = lineId;
    op.afterLineId = n > 1 ? r.work.at(n - 1)->lineId : 0;
    op.oldAuthor = node->author;
    op.oldText = node->text;
    r.work.erase(lineId);
    r.plan->ops.add(op);
    r.plan->applied++;
}

void doEdit(Replay& r, int lineId, const string& author, const string& text) {
    AvlNode* node = r.work.find(lineId);
    Op op;
    op.type = OP_EDIT;
    op.lineId = lineId;
    op.oldAuthor = node->author;
    op.oldText = node->text;
    op.author = author;
    op.text = text;
    r.work.edit(lineId, author, text);
    r.plan->ops.add(op);
    r.plan->applied++;
}

// A conflict on op. Uses the remembered answer for this LineID if there is
// one, otherwise asks. Then keeps current's version or takes incoming's.
void conflict(Replay& r, const Op& op) {
    char answer;
    if (r.remembered.contains(op.lineId)) {
        answer = r.remembered.get(op.lineId);
    } else {
        MergeConflict c;
        c.lineId = op.lineId;
        AvlNode* mine = r.work.find(op.lineId);
        c.currentDeleted = mine == nullptr;
        if (mine != nullptr) {
            c.currentAuthor = mine->author;
            c.currentText = mine->text;
        }
        c.incomingDeleted = op.type == OP_DELETE;
        if (op.type != OP_DELETE) {
            c.incomingAuthor = op.author;
            c.incomingText = op.text;
        }
        answer = r.io->askFn == nullptr ? 'k' : r.io->askFn(r.io->context, c);
        c.answer = answer;
        r.plan->conflicts.add(c);
        if (answer == 'a') {
            r.aborted = true;
            return;
        }
        r.remembered.put(op.lineId, answer);
    }
    if (answer == 'k') {
        r.plan->kept++;
        return;
    }
    //take the incoming version
    if (op.type == OP_DELETE) {
        doDelete(r, op.lineId);
    } else if (r.work.find(op.lineId) != nullptr) {
        doEdit(r, op.lineId, op.author, op.text);
    } else {
        //edit vs delete: re-insert after current's DeleteLine's prevLineID,
        //or at the end if that line is gone too
        int anchor = r.touched.get(op.lineId).prevLineId;
        if (anchor != 0 && r.work.find(anchor) == nullptr) {
            anchor = lastLineId(r.work);
        }
        doInsert(r, op.lineId, anchor, op.author, op.text);
    }
}

bool touchedHow(Replay& r, int lineId, bool deleted) {
    if (!r.touched.contains(lineId)) {
        return false;
    }
    return deleted ? r.touched.get(lineId).deleted : r.touched.get(lineId).edited;
}

// One incoming op, following the table in spec 5.6.
void replayOp(Replay& r, const Op& op) {
    AvlNode* line = r.work.find(op.lineId);
    if (op.type == OP_INSERT) {
        if (line != nullptr) {
            r.plan->skipped++;                       //the line already exists
        } else if (op.afterLineId == 0 || r.work.find(op.afterLineId) != nullptr) {
            doInsert(r, op.lineId, op.afterLineId, op.author, op.text);
        } else {
            //the anchor was deleted on current: append and add a note
            doInsert(r, op.lineId, lastLineId(r.work), op.author, op.text);
            r.plan->noted++;
            if (r.io->noteFn != nullptr) {
                r.io->noteFn(r.io->context, op.lineId, op.afterLineId);
            }
        }
    } else if (op.type == OP_DELETE) {
        if (line == nullptr) {
            r.plan->skipped++;                       //already missing
        } else if (touchedHow(r, op.lineId, false)) {
            conflict(r, op);                         //current edited it
        } else {
            doDelete(r, op.lineId);
        }
    } else {
        if (line == nullptr) {
            if (touchedHow(r, op.lineId, true)) {
                conflict(r, op);                     //current deleted it
            } else {
                r.plan->skipped++;
            }
        } else if (line->text == op.text) {
            r.plan->skipped++;                       //already says this
        } else if (touchedHow(r, op.lineId, false)) {
            conflict(r, op);                         //both edited it
        } else {
            doEdit(r, op.lineId, op.author, op.text);
        }
    }
}

}  // namespace

void planMerge(Document& incoming, Document& current, CommitDag& dag, MergeIo& io,
               MergePlan& plan) {
    plan = MergePlan();
    if (&incoming == &current || incoming.fileId() == current.fileId()) {
        plan.status = MERGE_SAME_DOCUMENT;
        return;
    }
    if (current.hasChanges() || incoming.hasChanges()) {
        plan.status = MERGE_UNSAVED;
        return;
    }

    //(1) up to date / LCA
    Commit* target = current.head();
    Commit* source = incoming.head();
    DynArray<bool> targetMarks;
    DynArray<bool> sourceMarks;
    dag.markAncestors(target, targetMarks);
    dag.markAncestors(source, sourceMarks);
    if (targetMarks.get(source->id)) {
        plan.status = MERGE_UP_TO_DATE;
        return;
    }
    plan.base = mergeBase(dag, target, source);
    if (plan.base == nullptr) {
        plan.status = MERGE_NO_COMMON;
        return;
    }

    //(2) incoming commits, pushed so they pop oldest-first
    Stack<Commit*> incomingCommits;
    for (Commit* c = source; c != nullptr && !targetMarks.get(c->id); c = c->parents[0]) {
        incomingCommits.push(c);
    }

    //(3) the touched set of current's branch
    Replay r;
    r.io = &io;
    r.plan = &plan;
    for (Commit* c = target; c != nullptr && !sourceMarks.get(c->id); c = c->parents[0]) {
        for (int i = 0; i < c->ops.size(); i++) {
            const Op& op = c->ops.get(i);
            if (op.type == OP_INSERT) {
                continue;
            }
            Touch t;
            if (r.touched.contains(op.lineId)) {
                t = r.touched.get(op.lineId);
            }
            if (op.type == OP_EDIT) {
                t.edited = true;
            } else {
                t.deleted = true;
                t.prevLineId = op.afterLineId;
            }
            r.touched.put(op.lineId, t);
        }
    }

    //(4) replay every incoming op on a working copy of current's text
    r.work = current.savedText();
    while (!incomingCommits.isEmpty() && !r.aborted) {
        Commit* c = incomingCommits.pop();
        for (int i = 0; i < c->ops.size() && !r.aborted; i++) {
            replayOp(r, c->ops.get(i));
        }
    }
    if (r.aborted) {
        plan.ops.clear();
        plan.status = MERGE_ABORTED;
        return;
    }
    plan.lineCount = r.work.lineCount();
    plan.status = MERGE_READY;
}

Commit* applyMerge(Document& incoming, Document& current, const MergePlan& plan, int tick) {
    return current.commitOps(plan.ops, tick, incoming.head());
}
