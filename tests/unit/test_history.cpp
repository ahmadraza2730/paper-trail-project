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

// The spec's running example (the same one test_search.cpp rebuilds):
// recipes.txt c1 -> c2, fork vegan.txt, vegan c3, recipes c4.
static void testSpecExampleAndMerge() {
    CommitDag dag;
    int nextLineId = 1;
    Document* recipes = new Document(1, dag, nextLineId, 1);
    recipes->add("alice", PANCAKES);
    recipes->add("bob", HONEY);
    recipes->add("alice", COOK);
    Commit* c2 = recipes->save(2);
    Document* vegan = forkDocument(*recipes, 2);
    vegan->edit(2, "carol", MAPLE);
    vegan->add("carol", BERRIES);
    Commit* c3 = vegan->save(3);
    recipes->add("alice", WARM);
    Commit* c4 = recipes->save(4);

    check(c2->name() == "c2" && c3->name() == "c3" && c4->name() == "c4", "c2, c3, c4");
    check(dag.find(1)->parentCount == 0, "c1 is a root");
    check(c3->parents[0] == c2 && c4->parents[0] == c2, "c3 and c4 both grow from c2");
    check(vegan->savedText().find(4) != nullptr && recipes->savedText().find(5) != nullptr,
          "berries is L4, warm is L5 (one global LineID counter)");
    check(opsText(c3->ops) == "E2 I4@3 ", "c3 ops: EditLine L2, InsertLine L4");
    check(c3->filter->mightContain("honey"), "c3's filter keeps honey (copied from c2)");
    check(c3->filter->mightContain("maple") && !c2->filter->mightContain("maple"),
          "maple added in c3 only");

    //history API
    check(dag.findByName("c3") == c3 && dag.findByName("C3") == c3 && dag.findByName("3") == c3,
          "findByName");
    check(dag.findByName("c99") == nullptr && dag.findByName("cx") == nullptr &&
              dag.findByName("c") == nullptr && dag.findByName("") == nullptr,
          "findByName misses");
    check(dag.isAncestor(c2, c3) && dag.isAncestor(c2, c4) && !dag.isAncestor(c3, c4) &&
              dag.isAncestor(c3, c3), "isAncestor");
    check(mergeBase(dag, c3, c4) == c2 && mergeBase(dag, c4, c3) == c2, "merge base of c3, c4 is c2");
    check(materialized(dag, c2) == "L1 [alice] " + string(PANCAKES) + "|L2 [bob] " + HONEY +
                                       "|L3 [alice] " + COOK + "|", "materialize c2");

    //merge vegan.txt into recipes.txt
    MergePlan plan;
    planMerge(*vegan, *recipes, dag, plan);
    check(plan.status == MERGE_READY && plan.base == c2, "merge ready, base c2");
    check(plan.conflicts.isEmpty(), "no conflicts");
    check(opsText(plan.ops) == "E2 I4@3 ", "merge brings vegan's edit and new line");
    check(recipes->head() == c4, "planning changes nothing");
    Commit* c5 = applyMerge(*vegan, *recipes, plan, 5);
    check(c5->name() == "c5" && c5->parentCount == 2 && c5->parents[0] == c4 &&
              c5->parents[1] == c3, "c5 has parents c4 (current) and c3 (incoming)");
    string merged = "L1 [alice] " + string(PANCAKES) + "|L2 [carol] " + MAPLE + "|L3 [alice] " +
                    COOK + "|L4 [carol] " + BERRIES + "|L5 [alice] " + WARM + "|";
    check(shown(recipes->savedText()) == merged, "merged saved text");
    check(shown(recipes->workingText()) == merged, "merged working text");
    check(materialized(dag, c5) == merged, "materialize c5");
    check(c5->filter->mightContain("berries") && c5->filter->mightContain("warm"),
          "c5's filter has both sides' tokens");

    planMerge(*vegan, *recipes, dag, plan);
    check(plan.status == MERGE_UP_TO_DATE, "merging again: up to date");

    //the other way: vegan picks up recipes' warm line
    planMerge(*recipes, *vegan, dag, plan);
    check(plan.status == MERGE_READY && plan.base == c3, "base is vegan's head c3");
    check(opsText(plan.ops) == "I5@4 ", "only L5 comes over");
    applyMerge(*recipes, *vegan, plan, 6);
    check(shown(vegan->savedText()) == merged, "both documents now agree");

    //reference counting: recipes goes, vegan's history keeps c1..c5 alive
    int before = dag.liveCount();
    delete recipes;
    check(dag.liveCount() == before, "no commit freed while vegan still reaches them all");
    delete vegan;
    check(dag.liveCount() == 0, "all freed when no document is left");
    check(dag.find(3) == nullptr, "freed commits are not found");
}

static void testConflicts() {
    CommitDag dag;
    int nextLineId = 1;
    Document a(1, dag, nextLineId, 1);
    a.add("x", "one");
    a.add("x", "two");
    a.add("x", "three");
    a.add("x", "four");
    a.save(2);
    Document b(2, a);

    a.edit(1, "alice", "ONE (a)");     // both edit L1 differently -> conflict
    b.edit(1, "bob", "ONE (b)");
    a.edit(2, "alice", "TWO");         // both make the same edit -> fine
    b.edit(2, "alice", "TWO");
    a.erase(3);                         // a deletes L3, b edits it -> conflict
    b.edit(3, "bob", "THREE");
    b.erase(4);                         // b deletes L4, a untouched -> deleted
    b.insert(1, "bob", "zero");         // new at the top
    a.save(3);
    b.save(4);

    MergePlan plan;
    planMerge(b, a, dag, plan);
    check(plan.status == MERGE_READY, "ready");
    check(plan.conflicts.size() == 2, "two conflicts");
    const MergeConflict& c1 = plan.conflicts.get(0);
    check(c1.lineId == 1 && c1.baseNumber == 1 && c1.currentText == "ONE (a)" &&
              c1.incomingText == "ONE (b)" && !c1.currentDeleted && !c1.incomingDeleted,
          "conflict on L1");
    const MergeConflict& c2 = plan.conflicts.get(1);
    check(c2.lineId == 3 && c2.currentDeleted && c2.incomingText == "THREE", "conflict on L3");
    applyMerge(b, a, plan, 5);
    check(shown(a.savedText()) == "L5 [bob] zero|L1 [alice] ONE (a)|L2 [alice] TWO|",
          "current wins conflicts, takes the rest: " + shown(a.savedText()));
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
    MergePlan plan;
    planMerge(b, a, dag, plan);
    check(plan.status == MERGE_NO_COMMON && plan.base == nullptr, "unrelated documents");
    planMerge(a, a, dag, plan);
    check(plan.status == MERGE_SAME_DOCUMENT, "same document");

    Document c(3, a);
    c.add("y", "c");
    c.save(5);
    a.add("x", "staged");
    planMerge(c, a, dag, plan);
    check(plan.status == MERGE_UNSAVED, "current has staged edits");
    a.discard();
    planMerge(c, a, dag, plan);
    check(plan.status == MERGE_READY && opsText(plan.ops) == "I3@1 ", "after discard: ready");
    //incoming's staged edits are ignored: only its saved text counts
    c.add("y", "not saved");
    planMerge(c, a, dag, plan);
    check(opsText(plan.ops) == "I3@1 ", "incoming's staged lines are not merged");
}

// Two documents merge into each other twice (criss-cross). The merge base must
// still be a common ancestor that no other common ancestor descends from.
static void testCrissCross() {
    CommitDag dag;
    int nextLineId = 1;
    Document a(1, dag, nextLineId, 1);
    a.add("x", "base");
    a.save(2);
    Document b(2, a);
    a.add("a", "a1");
    a.save(3);
    b.add("b", "b1");
    b.save(4);
    MergePlan plan;
    planMerge(b, a, dag, plan);
    applyMerge(b, a, plan, 5);
    planMerge(a, b, dag, plan);
    check(plan.base->name() == "c4", "base for b is its own head c4");
    applyMerge(a, b, plan, 6);
    check(shown(a.savedText()) == shown(b.savedText()), "same text after merging both ways");

    a.add("a", "a2");
    a.save(7);
    b.edit(1, "b", "BASE");
    b.save(8);
    Commit* base = mergeBase(dag, a.head(), b.head());
    check(base != nullptr && base->name() == "c5", "base after criss-cross is c5 (c6 does not reach a)");
    check(dag.isAncestor(base, a.head()) && dag.isAncestor(base, b.head()), "it is common");
    planMerge(b, a, dag, plan);
    applyMerge(b, a, plan, 9);
    check(shown(a.savedText()) == "L1 [b] BASE|L3 [b] b1|L2 [a] a1|L4 [a] a2|", "criss-cross result: " + shown(a.savedText()));

    DynArray<bool> marks;
    dag.markAncestors(a.head(), marks);
    int count = 0;
    for (int i = 0; i < marks.size(); i++) {
        if (marks.get(i)) {
            count++;
        }
    }
    check(count == 9 && marks.size() == dag.idLimit(), "c9 reaches all 9 commits");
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
    testSpecExampleAndMerge();
    testConflicts();
    testRefused();
    testCrissCross();
    testMaterializeEveryCommit();
    long long leaked = liveAllocations() - before;
    check(leaked == 0, "no leaked allocations: " + to_string(leaked));
    cout << "history: " << passed << " passed, " << failed << " failed" << endl;
    return failed == 0 ? 0 : 1;
}
