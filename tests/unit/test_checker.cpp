// Unit tests for the testing tools: the invariant checker must PASS on
// healthy data and FAIL (with the right rule name) on data where a bug was
// planted on purpose; the fuzzer's generator must be the spec's LCG and
// repeatable. Run with `make unit`.

#include "testing/Checker.h"
#include "testing/Fuzzer.h"
#include "document/Document.h"
#include "history/Merge.h"
#include "search/Search.h"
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

// ---------- document text ----------

static void testText() {
    DocText text;
    for (int i = 1; i <= 50; i++) {
        text.insertAt(1 + (i * 7) % (text.lineCount() + 1), i, "alice", "line " + to_string(i));
    }
    for (int id = 2; id <= 50; id += 3) {
        text.erase(id);
    }
    InvariantFailure fail;
    check(checkText(text, "a.txt", "", fail), "50 inserts and 17 erases keep the AVL tree valid");

    //plant a bug: a node with a wrong subtree size
    AvlNode* node = text.at(5);
    node->size += 1;
    check(!checkText(text, "a.txt", "", fail) && fail.name == "avl-size",
          "a wrong subtree size is caught as avl-size (" + fail.name + ")");
    check(fail.detail.find("a.txt") == 0, "the detail names the document: " + fail.detail);
    node->size -= 1;

    //plant a bug: a wrong height
    node->height += 5;
    check(!checkText(text, "a.txt", "", fail) && fail.name == "avl-height",
          "a wrong height is caught as avl-height");
    node->height -= 5;
    check(checkText(text, "a.txt", "", fail), "valid again once repaired");
}

// ---------- DAG, history, filter ----------

static void testHistory() {
    CommitDag dag;
    int nextLine = 1;
    Document* a = new Document(1, dag, nextLine, 1);
    a->add("alice", "Pancakes need eggs and flour.");
    a->add("bob", "Serve with honey.");
    a->save(3);
    Document* b = forkDocument(*a, 2);
    b->edit(2, "carol", "Serve with maple syrup.");
    b->save(5);
    a->add("alice", "Best served warm.");
    a->save(7);
    MergePlan plan;
    planMerge(*b, *a, dag, plan);
    applyMerge(*b, *a, plan, 9);

    DynArray<Commit*> heads;
    DynArray<string> owners;
    heads.add(a->head());
    owners.add("a.txt");
    heads.add(b->head());
    owners.add("b.txt");
    InvariantFailure fail;
    check(checkDag(dag, heads, owners, fail), "healthy DAG after save, fork and merge");
    check(checkHistory(dag, a->head(), a->savedText(), "a.txt", fail),
          "a.txt's saved text equals the replay of its head");
    check(checkHeadFilter(a->head(), a->savedText(), "a.txt", fail),
          "every saved token is in a.txt's head filter");

    //a head the checker is not told about: the reference counts no longer add up
    DynArray<Commit*> onlyA;
    DynArray<string> onlyAOwner;
    onlyA.add(a->head());
    onlyAOwner.add("a.txt");
    check(!checkDag(dag, onlyA, onlyAOwner, fail) && fail.name == "dag-refcount",
          "a missing head reference is caught as dag-refcount");

    //a wrong depth
    a->head()->depth += 1;
    check(!checkDag(dag, heads, owners, fail) && fail.name == "dag-depth",
          "a wrong depth is caught as dag-depth: " + fail.detail);
    a->head()->depth -= 1;

    //saved text that no longer matches the history
    a->savedText().edit(a->savedText().at(1)->lineId, "mallory", "changed behind history's back");
    check(!checkHistory(dag, a->head(), a->savedText(), "a.txt", fail) &&
              fail.name == "saved-history",
          "saved text that differs from the replay is caught as saved-history");
    //the edit also put a token in the text that the head filter never saw
    check(!checkHeadFilter(a->head(), a->savedText(), "a.txt", fail) &&
              fail.name == "bloom-false-negative",
          "a token missing from the head filter is caught: " + fail.detail);

    delete b;
    delete a;
}

// ---------- word index ----------

static void testIndex() {
    BPlusTree index;
    DocText text;
    text.insertAt(1, 1, "alice", "eggs and flour and eggs");
    text.insertAt(2, 2, "bob", "Serve with honey");
    WordIndex& words = index.asWordIndex();
    for (int n = 1; n <= text.lineCount(); n++) {
        indexInsertLine(words, 7, text.at(n)->lineId, text.at(n)->text);
    }
    DynArray<int> files;
    DynArray<DocText*> texts;
    files.add(7);
    texts.add(&text);
    InvariantFailure fail;
    check(checkIndex(index, files, texts, fail), "index matches the saved text");

    index.addPosting("ghost", 7, 99);
    check(!checkIndex(index, files, texts, fail) && fail.name == "index-posting",
          "an extra posting is caught as index-posting: " + fail.detail);
    index.removePosting("ghost", 7, 99);

    index.removePosting("honey", 7, 2);
    check(!checkIndex(index, files, texts, fail) && fail.name == "index-posting",
          "a missing posting is caught as index-posting: " + fail.detail);
    index.addPosting("honey", 7, 2);
    check(checkIndex(index, files, texts, fail), "repaired index passes");
}

// ---------- blocklist ----------

static void testBlocklist() {
    Blocklist list(64, 3);
    list.block("spam");
    list.block("scam");
    list.unblock("spam");
    InvariantFailure fail;
    check(checkBlocklist(list, fail), "blocklist after block, block, unblock is valid");
}

// ---------- the fuzzer's generator ----------

static void testRandom() {
    FuzzRandom rng(42);
    unsigned long long expected = (42ULL * 1103515245ULL + 12345ULL) % 2147483648ULL;
    check(rng.next() == expected, "first number is (42 * 1103515245 + 12345) mod 2^31");
    unsigned long long second = (expected * 1103515245ULL + 12345ULL) % 2147483648ULL;
    check(rng.next() == second, "second number follows the same formula");

    FuzzRandom x(2026);
    FuzzRandom y(2026);
    bool same = true;
    for (int i = 0; i < 1000; i++) {
        same = same && x.pick(97) == y.pick(97);
    }
    check(same, "the same seed gives the same 1000 picks");

    FuzzRandom z(7);
    bool inRange = true;
    for (int i = 0; i < 1000; i++) {
        int v = z.pick(10);
        inRange = inRange && v >= 0 && v < 10;
    }
    check(inRange, "pick(10) stays in 0..9");
}

int main() {
    long long before = liveAllocations();
    testText();
    testHistory();
    testIndex();
    testBlocklist();
    testRandom();
    long long leaked = liveAllocations() - before;
    check(leaked == 0, "no leaked allocations: " + to_string(leaked));
    cout << "checker: " << passed << " passed, " << failed << " failed" << endl;
    return failed == 0 ? 0 : 1;
}
