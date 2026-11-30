// Unit tests for the history queries: LCA by stamping, log, view, common.
// Run with `make unit`.

#include "history/Queries.h"
#include "history/Merge.h"
#include "document/Document.h"
#include "foundation/AllocTracker.h"
#include <iostream>
#include <sstream>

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

static string names(const DynArray<Commit*>& list) {
    string out = "";
    for (int i = 0; i < list.size(); i++) {
        if (i > 0) {
            out += " ";
        }
        out += list.get(i)->name();
    }
    return out;
}

// Runs fn's printing into a string instead of the screen.
struct Capture {
    stringstream buffer;
    streambuf* old;
    Capture() { old = cout.rdbuf(buffer.rdbuf()); }
    ~Capture() { cout.rdbuf(old); }
    string text() { return buffer.str(); }
};


// c1 -> c2 -> {c3, c4}: the spec's pancake shape.
static void testSpecShape() {
    CommitDag dag;
    DynArray<Op> noOps;
    AncestorStamps stamps;
    Commit* c1 = dag.createRoot(1, 1);
    dag.retain(c1);
    Commit* c2 = dag.createCommit(c1, nullptr, noOps, 0, 1, 6);
    Commit* c3 = dag.createCommit(c2, nullptr, noOps, 0, 2, 10);
    Commit* c4 = dag.createCommit(c2, nullptr, noOps, 0, 1, 14);
    dag.retain(c3);
    dag.retain(c4);

    check(c1->depth == 0 && c2->depth == 1 && c3->depth == 2 && c4->depth == 2, "depths 0 1 2 2");

    CommonAncestorResult r;
    lowestCommonAncestor(stamps, dag, c4, c3, r);
    check(r.lca == c2, "LCA(c4, c3) = c2");
    check(names(r.aheadA) == "c4", "c4 side ahead: c4");
    check(names(r.aheadB) == "c3", "c3 side ahead: c3");

    lowestCommonAncestor(stamps, dag, c4, c4, r);
    check(r.lca == c4 && r.aheadA.isEmpty() && r.aheadB.isEmpty(), "LCA of a head with itself");

    lowestCommonAncestor(stamps, dag, c4, c2, r);
    check(r.lca == c2 && names(r.aheadA) == "c4" && r.aheadB.isEmpty(),
          "LCA when one head is an ancestor of the other");

    lowestCommonAncestor(stamps, dag, c2, c4, r);
    check(r.lca == c2 && r.aheadA.isEmpty() && names(r.aheadB) == "c4", "same, swapped");

    //a merge commit c5 = merge c3 into c4 (parents c4, c3)
    Commit* c5 = dag.createCommit(c4, c3, noOps, 0, 1, 15);
    dag.retain(c5);
    check(c5->depth == 3, "merge depth = 1 + max(2, 2)");
    lowestCommonAncestor(stamps, dag, c5, c3, r);
    check(r.lca == c3, "LCA(c5, c3) = c3 (c3 was merged in)");
    check(names(r.aheadA) == "c5 c4" && r.aheadB.isEmpty(), "c5 side ahead: c5 c4");

    //the stamps are never cleared: run many queries and the answers stay right
    bool stable = true;
    for (int i = 0; i < 200; i++) {
        lowestCommonAncestor(stamps, dag, c4, c3, r);
        stable = stable && r.lca == c2 && names(r.aheadA) == "c4" && names(r.aheadB) == "c3";
    }
    check(stable, "200 repeated queries give the same answer");

    //unrelated roots
    Commit* other = dag.createRoot(3, 20);
    dag.retain(other);
    lowestCommonAncestor(stamps, dag, c4, other, r);
    check(r.lca == nullptr, "unrelated heads share no ancestor");

    dag.release(c3);
    dag.release(c4);
    dag.release(c5);
    dag.release(other);
    dag.release(c1);
}

// Criss-cross: two common ancestors at the same depth. The lower ID wins.
//        r
//       / \.
//      x   y          depth 1
//      |\ /|
//      | X |
//      |/ \|
//     m1   m2         m1 = merge(x, y), m2 = merge(y, x), depth 2
static void testCrissCross() {
    CommitDag dag;
    DynArray<Op> noOps;
    AncestorStamps stamps;
    Commit* r = dag.createRoot(1, 1);
    dag.retain(r);
    Commit* x = dag.createCommit(r, nullptr, noOps, 0, 1, 2);
    Commit* y = dag.createCommit(r, nullptr, noOps, 0, 2, 3);
    Commit* m1 = dag.createCommit(x, y, noOps, 0, 1, 4);
    Commit* m2 = dag.createCommit(y, x, noOps, 0, 2, 5);
    dag.retain(m1);
    dag.retain(m2);

    CommonAncestorResult result;
    lowestCommonAncestor(stamps, dag, m1, m2, result);
    check(result.lca == x, "criss-cross: x and y tie on depth 1, lower ID x wins");
    check(names(result.aheadA) == "c4" && names(result.aheadB) == "c5",
          "criss-cross: each side is ahead by its own merge");

    dag.release(m1);
    dag.release(m2);
    dag.release(r);
}

// Real documents: log, view and common print what the spec shows.
static void testPrinting() {
    CommitDag dag;
    DynArray<Op> noOps;
    AncestorStamps stamps;
    int nextLine = 1;
    Document* recipes = new Document(1, dag, nextLine, 1);
    recipes->add("alice", "Pancakes need eggs and flour.");
    recipes->add("bob", "Serve with honey.");
    recipes->add("alice", "Cook five minutes per side.");
    recipes->save(6);
    Document* vegan = forkDocument(*recipes, 2);
    vegan->edit(2, "carol", "Serve with maple syrup.");
    vegan->insert(4, "carol", "Top with berries.");
    vegan->save(10);
    recipes->add("alice", "Best served warm.");
    recipes->save(14);

    {
        Capture out;
        printLog(recipes->head());
        check(out.text() ==
                  "c4 t=14 depth 2 ops 1 authors alice\n"
                  "c2 t=6 depth 1 ops 3 authors alice, bob\n"
                  "c1 t=1 depth 0 root\n",
              "log of recipes.txt");
    }
    {
        Capture out;
        bool ok = printView(recipes->head(), "c2", "recipes.txt");
        check(ok && out.text() ==
                        "view c2 (read-only, 3 lines)\n"
                        "1 [alice] Pancakes need eggs and flour.\n"
                        "2 [bob] Serve with honey.\n"
                        "3 [alice] Cook five minutes per side.\n",
              "view c2");
    }
    {
        Capture out;
        bool ok = printView(recipes->head(), "c3", "recipes.txt");
        check(!ok && out.text() == "error: c3 is not in the first-parent history of recipes.txt\n",
              "view c3 is refused (it is vegan.txt's commit)");
    }
    {
        Capture out;
        bool ok = printView(recipes->head(), "c1", "recipes.txt");
        check(ok && out.text() == "view c1 (read-only, 0 lines)\n", "view of the empty root");
    }
    {
        Capture out;
        printCommon(stamps, dag, recipes->head(), "recipes.txt", vegan->head(), "vegan.txt");
        check(out.text() ==
                  "common ancestor: c2 (depth 1)\n"
                  "recipes.txt is 1 commit ahead (c4)\n"
                  "vegan.txt is 1 commit ahead (c3)\n",
              "common recipes.txt vegan.txt");
    }
    {
        Document* notes = new Document(3, dag, nextLine, 20);
        Capture out;
        bool ok = printCommon(stamps, dag, notes->head(), "notes.txt", vegan->head(), "vegan.txt");
        check(!ok && out.text() == "error: notes.txt and vegan.txt share no common ancestor\n",
              "common of unrelated documents");
        delete notes;
    }
    delete vegan;
    delete recipes;
}

int main() {
    long long before = liveAllocations();
    testSpecShape();
    testCrissCross();
    testPrinting();
    long long leaked = liveAllocations() - before;
    check(leaked == 0, "no leaked allocations: " + to_string(leaked));
    cout << "queries: " << passed << " passed, " << failed << " failed" << endl;
    return failed == 0 ? 0 : 1;
}
