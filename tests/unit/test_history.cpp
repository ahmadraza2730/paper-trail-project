// Unit tests for the commit DAG (commits, parents, filters, reference
// counting, materialize, ancestors) and for fork and merge.
// Run with `make unit`.

#include "history/CommitDag.h"
#include "history/Merge.h"
#include "document/Document.h"
#include "foundation/AllocTracker.h"
#include <iostream>

using namespace std;

static int passed = 0;
static int failed = 0;

static void check(bool ok, const string& what) {
    if (ok) {
        passed++;
    } else {
        failed++;
        cout << "FAIL: " << what << endl;
    }
}

static string shown(DocText& t) {
    string out = "";
    for (int n = 1; n <= t.lineCount(); n++) {
        AvlNode* node = t.at(n);
        out += "L" + to_string(node->lineId) + " [" + node->author + "] " + node->text + "|";
    }
    return out;
}

static string opsText(const DynArray<Op>& ops) {
    string out = "";
    for (int i = 0; i < ops.size(); i++) {
        const Op& op = ops.get(i);
        if (op.type == OP_INSERT) {
            out += "I" + to_string(op.lineId) + "@" + to_string(op.afterLineId) + " ";
        } else if (op.type == OP_DELETE) {
            out += "D" + to_string(op.lineId) + " ";
        } else {
            out += "E" + to_string(op.lineId) + " ";
        }
    }
    return out;
}

static string materialized(CommitDag& dag, Commit* c) {
    DocText t;
    dag.materialize(c, t);
    return shown(t);
}

static const char* PANCAKES = "Pancakes need eggs and flour.";
static const char* HONEY = "Serve with honey.";
static const char* COOK = "Cook five minutes per side.";
static const char* MAPLE = "Serve with maple syrup.";
static const char* BERRIES = "Top with berries.";
static const char* WARM = "Best served warm.";

// ---------- a scripted MergeIo: answers come from a list, notes are counted ----------

struct Answers {
    const char* list;  // one character per conflict: 'k', 't' or 'a'
    int next;
    int asked;
    int notes;
    string lastNote;
};

static char answerNext(void* c, const MergeConflict&) {
    Answers* a = (Answers*)c;
    a->asked++;
    char x = a->list[a->next];
    a->next++;
    return x;
}

static void noteSeen(void* c, int lineId, int anchor) {
    Answers* a = (Answers*)c;
    a->notes++;
    a->lastNote = "L" + to_string(lineId) + " anchor L" + to_string(anchor);
}

static MergeIo ioFor(Answers& a) {
    MergeIo io;
    io.context = &a;
    io.askFn = answerNext;
    io.noteFn = noteSeen;
    return io;
}

static string counts(const MergePlan& p) {
    return to_string(p.applied) + " applied, " + to_string(p.skipped) + " skipped, " +
           to_string(p.kept) + " kept, " + to_string(p.noted) + " noted";
}

// The starting point of every spec 5.6 example: recipes.txt saved at c2 with
// L1 to L3, and vegan.txt forked from it. The caller deletes both.
static void startExample(CommitDag& dag, int& nextLineId, Document*& recipes, Document*& vegan) {
    recipes = new Document(1, dag, nextLineId, 1);
    recipes->add("alice", PANCAKES);
    recipes->add("bob", HONEY);
    recipes->add("alice", COOK);
    recipes->save(2);
    vegan = forkDocument(*recipes, 2);
}

// Spec 5.5 history, then 5.6 Example A and Example D.
static void testExamplesAandD() {
    CommitDag dag;
    int nextLineId = 1;
    Document* recipes;
    Document* vegan;
    startExample(dag, nextLineId, recipes, vegan);
    Commit* c2 = recipes->head();
    vegan->edit(2, "carol", MAPLE);
    vegan->insert(4, "carol", BERRIES);
    Commit* c3 = vegan->save(3);
    recipes->add("alice", WARM);
    Commit* c4 = recipes->save(4);

    check(c2->name() == "c2" && c3->name() == "c3" && c4->name() == "c4", "c2, c3, c4");
    check(c3->parents[0] == c2 && c4->parents[0] == c2, "c3 and c4 both grow from c2");
    check(opsText(c3->ops) == "E2 I4@3 ", "c3 ops: EditLine L2, InsertLine(L4, anchor L3)");
    check(c3->filter->mightContain("honey"), "c3's filter keeps honey (copied from c2)");
    check(mergeBase(dag, c3, c4) == c2 && mergeBase(dag, c4, c3) == c2, "LCA of c3, c4 is c2");
    check(dag.isAncestor(c2, c3) && !dag.isAncestor(c3, c4), "isAncestor");

    //Example A: merge vegan.txt into recipes.txt
    Answers none = {"", 0, 0, 0, ""};
    MergeIo io = ioFor(none);
    MergePlan plan;
    planMerge(*vegan, *recipes, dag, io, plan);
    check(plan.status == MERGE_READY && plan.base == c2, "A: ready, LCA c2");
    check(counts(plan) == "2 applied, 0 skipped, 0 kept, 0 noted", "A: " + counts(plan));
    check(opsText(plan.ops) == "E2 I4@3 " && none.asked == 0, "A: no conflicts");
    check(recipes->head() == c4, "planning changes nothing");
    Commit* c5 = applyMerge(*vegan, *recipes, plan, 5);
    check(c5->name() == "c5" && c5->parentCount == 2 && c5->parents[0] == c4 &&
              c5->parents[1] == c3 && c5->depth == 3, "A: c5 parents c4, c3, depth 3");
    string a = "L1 [alice] " + string(PANCAKES) + "|L2 [carol] " + MAPLE + "|L3 [alice] " + COOK +
               "|L4 [carol] " + BERRIES + "|L5 [alice] " + WARM + "|";
    check(shown(recipes->savedText()) == a, "A: L4 goes right after L3, ahead of L5");
    check(materialized(dag, c5) == a, "A: materialize c5");
    check(c5->filter->mightContain("berries") && c5->filter->mightContain("warm"),
          "c5's filter ORs both parents");

    planMerge(*vegan, *recipes, dag, io, plan);
    check(plan.status == MERGE_UP_TO_DATE, "merging again: already up to date");

    //Example D: merge recipes.txt into vegan.txt replays c4 then c5
    planMerge(*recipes, *vegan, dag, io, plan);
    check(plan.status == MERGE_READY && plan.base == c3, "D: LCA is c3");
    check(counts(plan) == "1 applied, 2 skipped, 0 kept, 0 noted", "D: " + counts(plan));
    Commit* c6 = applyMerge(*recipes, *vegan, plan, 6);
    check(c6->depth == 4 && c6->parents[0] == c3 && c6->parents[1] == c5, "D: c6 depth 4");
    string d = "L1 [alice] " + string(PANCAKES) + "|L2 [carol] " + MAPLE + "|L3 [alice] " + COOK +
               "|L5 [alice] " + WARM + "|L4 [carol] " + BERRIES + "|";
    check(shown(vegan->savedText()) == d, "D: warm lands before berries in vegan.txt");

    int before = dag.liveCount();
    delete recipes;
    check(dag.liveCount() == before, "no commit freed while vegan still reaches them all");
    delete vegan;
    check(dag.liveCount() == 0, "all freed when no document is left");
}

// Example B: edit vs edit (take) and delete vs edit (keep).
static void testExampleB() {
    CommitDag dag;
    int nextLineId = 1;
    Document* recipes;
    Document* vegan;
    startExample(dag, nextLineId, recipes, vegan);
    vegan->edit(1, "carol", "Pancakes need flax and flour.");
    vegan->erase(3);
    vegan->save(3);
    recipes->edit(1, "alice", "Pancakes need eggs, flour and milk.");
    recipes->edit(3, "alice", "Cook four minutes per side.");
    recipes->save(4);

    Answers ans = {"tk", 0, 0, 0, ""};
    MergeIo io = ioFor(ans);
    MergePlan plan;
    planMerge(*vegan, *recipes, dag, io, plan);
    check(ans.asked == 2 && plan.conflicts.size() == 2, "B: two conflicts asked");
    const MergeConflict& c1 = plan.conflicts.get(0);
    check(c1.lineId == 1 && c1.currentText == "Pancakes need eggs, flour and milk." &&
              c1.incomingText == "Pancakes need flax and flour." && !c1.currentDeleted &&
              !c1.incomingDeleted, "B: conflict on L1 (edit vs edit)");
    const MergeConflict& c2 = plan.conflicts.get(1);
    check(c2.lineId == 3 && c2.incomingDeleted && c2.currentText == "Cook four minutes per side.",
          "B: conflict on L3 (delete vs edit)");
    check(counts(plan) == "1 applied, 0 skipped, 1 kept, 0 noted", "B: " + counts(plan));
    check(plan.ops.size() == 1 && plan.ops.get(0).oldText == "Pancakes need eggs, flour and milk.",
          "B: recorded EditLine's old text comes from the working copy");
    applyMerge(*vegan, *recipes, plan, 5);
    check(shown(recipes->savedText()) == "L1 [carol] Pancakes need flax and flour.|L2 [bob] " +
                                             string(HONEY) + "|L3 [alice] Cook four minutes per side.|",
          "B: result");
    delete recipes;
    delete vegan;
}

// Example C: edit vs a line current deleted, with the anchor consequence.
static void testExampleC(bool take) {
    CommitDag dag;
    int nextLineId = 1;
    Document* recipes;
    Document* vegan;
    startExample(dag, nextLineId, recipes, vegan);
    vegan->edit(2, "carol", MAPLE);
    vegan->insert(3, "carol", "Add vanilla.");
    vegan->save(3);
    recipes->erase(2);
    recipes->save(4);

    Answers ans = {take ? "t" : "k", 0, 0, 0, ""};
    MergeIo io = ioFor(ans);
    MergePlan plan;
    planMerge(*vegan, *recipes, dag, io, plan);
    check(plan.conflicts.size() == 1 && plan.conflicts.get(0).currentDeleted &&
              plan.conflicts.get(0).incomingText == MAPLE, "C: conflict on L2 (edit vs delete)");
    applyMerge(*vegan, *recipes, plan, 5);
    if (take) {
        check(counts(plan) == "2 applied, 0 skipped, 0 kept, 0 noted", "C take: " + counts(plan));
        check(shown(recipes->savedText()) == "L1 [alice] " + string(PANCAKES) + "|L2 [carol] " +
                                                 MAPLE + "|L4 [carol] Add vanilla.|L3 [alice] " +
                                                 COOK + "|",
              "C take: L2 back after L1, L4 after L2");
        check(ans.notes == 0, "C take: no note");
    } else {
        check(counts(plan) == "1 applied, 0 skipped, 1 kept, 1 noted", "C keep: " + counts(plan));
        check(shown(recipes->savedText()) == "L1 [alice] " + string(PANCAKES) + "|L3 [alice] " +
                                                 COOK + "|L4 [carol] Add vanilla.|",
              "C keep: L4 appended at the end");
        check(ans.notes == 1 && ans.lastNote == "L4 anchor L2", "C keep: note names L4 and L2");
    }
    delete recipes;
    delete vegan;
}

// An answer is remembered per LineID; abort changes nothing.
static void testRememberAndAbort() {
    CommitDag dag;
    int nextLineId = 1;
    Document* recipes;
    Document* vegan;
    startExample(dag, nextLineId, recipes, vegan);
    vegan->edit(1, "carol", "one");
    vegan->save(3);
    vegan->edit(1, "carol", "two");
    vegan->save(4);
    recipes->edit(1, "alice", "mine");
    recipes->save(5);

    Answers ans = {"t", 0, 0, 0, ""};
    MergeIo io = ioFor(ans);
    MergePlan plan;
    planMerge(*vegan, *recipes, dag, io, plan);
    check(ans.asked == 1, "second edit of L1 follows the remembered take");
    check(counts(plan) == "2 applied, 0 skipped, 0 kept, 0 noted", "remember: " + counts(plan));

    Answers stop = {"a", 0, 0, 0, ""};
    MergeIo io2 = ioFor(stop);
    planMerge(*vegan, *recipes, dag, io2, plan);
    check(plan.status == MERGE_ABORTED && plan.ops.isEmpty(), "abort");
    check(shown(recipes->savedText()) == "L1 [alice] mine|L2 [bob] " + string(HONEY) +
                                             "|L3 [alice] " + COOK + "|", "abort changes nothing");
    delete recipes;
    delete vegan;
}

static void testRefused() {
    CommitDag dag;
    int nextLineId = 1;
    Document a(1, dag, nextLineId, 1);
    Document b(2, dag, nextLineId, 2);
    a.add("x", "a");
    a.save(3);
    b.add("x", "b");
    b.save(4);
    MergeIo io;
    MergePlan plan;
    planMerge(b, a, dag, io, plan);
    check(plan.status == MERGE_NO_COMMON && plan.base == nullptr, "unrelated documents");
    planMerge(a, a, dag, io, plan);
    check(plan.status == MERGE_SAME_DOCUMENT, "same document");

    Document c(3, a);
    c.add("y", "c");
    c.save(5);
    a.add("x", "staged");
    planMerge(c, a, dag, io, plan);
    check(plan.status == MERGE_UNSAVED, "current has staged edits");
    a.discard();
    c.add("y", "staged too");
    planMerge(c, a, dag, io, plan);
    check(plan.status == MERGE_UNSAVED, "incoming has staged edits");
    c.discard();
    planMerge(c, a, dag, io, plan);
    check(plan.status == MERGE_READY && opsText(plan.ops) == "I3@1 ", "after discard: ready");
}

// Every commit made during random work can be rebuilt from its ops.
static void testMaterializeEveryCommit() {
    CommitDag dag;
    int nextLineId = 1;
    Document a(1, dag, nextLineId, 1);
    DynArray<string> snapshots;  // snapshots.get(id) = text when commit id was made
    snapshots.add("");
    snapshots.add("");  // c1 is empty
    unsigned int seed = 7;
    for (int step = 0; step < 300; step++) {
        seed = seed * 1103515245u + 12345u;
        int n = a.lineCount();
        int r = (int)((seed >> 8) % 10);
        if (r < 5 || n == 0) {
            a.insert((int)((seed >> 3) % (n + 1)) + 1, "w", "s" + to_string(step));
        } else if (r < 7) {
            a.edit((int)((seed >> 3) % n) + 1, "e", "e" + to_string(step));
        } else if (r < 9) {
            a.erase((int)((seed >> 3) % n) + 1);
        } else if (a.save(step) != nullptr) {
            snapshots.add(shown(a.savedText()));
        }
    }
    bool ok = true;
    for (int id = 1; id < dag.idLimit(); id++) {
        if (materialized(dag, dag.find(id)) != snapshots.get(id)) {
            ok = false;
        }
    }
    check(ok && dag.idLimit() > 10, "materialize matches every saved snapshot");
}

int main() {
    long long before = liveAllocations();
    testExamplesAandD();
    testExampleB();
    testExampleC(true);
    testExampleC(false);
    testRememberAndAbort();
    testRefused();
    testMaterializeEveryCommit();
    long long leaked = liveAllocations() - before;
    check(leaked == 0, "no leaked allocations: " + to_string(leaked));
    cout << "history: " << passed << " passed, " << failed << " failed" << endl;
    return failed == 0 ? 0 : 1;
}
