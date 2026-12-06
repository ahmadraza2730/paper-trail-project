// Unit tests for DocText and Document: edits, staging, save, discard, fork.
// Run with `make unit`.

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

// "1 [alice] text|2 [bob] text|" for the working text
static string shown(Document& d) {
    string out = "";
    for (int n = 1; n <= d.lineCount(); n++) {
        int id;
        string author;
        string text;
        d.line(n, id, author, text);
        out += to_string(n) + " [" + author + "] " + text + "|";
    }
    return out;
}

static string savedShown(Document& d) {
    string out = "";
    for (int n = 1; n <= d.savedLineCount(); n++) {
        int id;
        string author;
        string text;
        d.savedLine(n, id, author, text);
        out += to_string(n) + " [" + author + "] " + text + "|";
    }
    return out;
}

static string idsOf(DocText& t) {
    string out = "";
    for (int n = 1; n <= t.lineCount(); n++) {
        out += to_string(t.at(n)->lineId) + " ";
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

static void testDocTextBasics() {
    DocText t;
    check(t.lineCount() == 0 && t.at(1) == nullptr, "empty text");
    check(t.insertAfter(0, 10, "a", "one") != nullptr, "insert at top");
    check(t.insertAfter(10, 11, "a", "three") != nullptr, "insert after 10");
    check(t.insertAt(2, 12, "b", "two") != nullptr, "insertAt middle");
    check(idsOf(t) == "10 12 11 ", "order 10 12 11");
    check(t.numberOf(11) == 3 && t.numberOf(99) == 0, "numberOf");
    check(t.insertAfter(99, 13, "a", "x") == nullptr, "missing anchor refused");
    check(t.insertAfter(0, 10, "a", "x") == nullptr, "duplicate LineID refused");
    check(t.insertAt(5, 13, "a", "x") == nullptr, "insertAt past end+1 refused");
    check(t.edit(12, "c", "TWO") && t.find(12)->author == "c", "edit by LineID");
    check(t.erase(10) && idsOf(t) == "12 11 " && t.find(10) == nullptr, "erase by LineID");
    check(!t.erase(10), "erase twice refused");
    check(t.byteSize() == 4 + 6, "bytes: TWO\\n three\\n");

    DocText copy(t);
    copy.edit(12, "z", "changed");
    check(t.find(12)->text == "TWO", "copy is deep");
    check(copy.find(12) != t.find(12), "copy has its own index");
    copy = t;
    check(copy.find(12)->text == "TWO" && idsOf(copy) == "12 11 ", "assignment");
    t.clear();
    check(t.lineCount() == 0 && t.find(12) == nullptr, "clear");
}

static void testDiffAndReplay() {
    DocText from;
    from.insertAt(1, 1, "a", "one");
    from.insertAt(2, 2, "a", "two");
    from.insertAt(3, 3, "a", "three");
    DocText to(from);
    to.erase(2);
    to.edit(3, "b", "THREE");
    to.insertAfter(0, 4, "b", "zero");
    to.insertAfter(1, 5, "b", "one and a half");
    to.insertAfter(5, 6, "b", "one and three quarters");

    DynArray<Op> ops;
    diffTexts(from, to, ops);
    check(opsText(ops) == "D2 I4@0 I5@1 I6@5 E3 ", "diff ops: " + opsText(ops));
    check(ops.get(0).oldText == "two" && ops.get(4).oldText == "three" &&
              ops.get(4).text == "THREE", "ops keep old and new text");

    DocText replay(from);
    for (int i = 0; i < ops.size(); i++) {
        check(replay.apply(ops.get(i)), "op applies");
    }
    check(idsOf(replay) == idsOf(to), "replay gives the same order");
    check(replay.find(3)->text == "THREE" && replay.find(3)->author == "b", "replay edit");

    DynArray<Op> none;
    diffTexts(to, replay, none);
    check(none.isEmpty(), "no diff between equal texts");
}

static void testEdits() {
    CommitDag dag;
    int nextLineId = 1;
    Document d(1, dag, nextLineId, 1);
    check(d.lineCount() == 0 && d.head()->name() == "c1", "new document: empty, root c1");
    check(d.add("alice", "Pancakes need eggs and flour.") == 1, "add -> L1");
    check(d.add("bob", "Serve with honey.") == 2, "add -> L2");
    check(d.add("alice", "Cook five minutes per side.") == 3, "add -> L3");
    check(shown(d) ==
              "1 [alice] Pancakes need eggs and flour.|2 [bob] Serve with honey.|"
              "3 [alice] Cook five minutes per side.|", "three adds");
    check(d.insert(1, "carol", "Breakfast:") == 4, "insert at 1");
    check(d.insert(5, "carol", "End.") == 5, "insert at count+1 appends");
    check(d.insert(7, "carol", "x") == -1 && d.insert(0, "carol", "x") == -1, "insert out of range");
    check(nextLineId == 6, "refused insert takes no LineID");
    check(d.edit(3, "dave", "Serve with maple syrup."), "edit 3");
    check(!d.edit(6, "dave", "x") && !d.edit(0, "dave", "x"), "edit out of range");
    check(d.erase(1) && !d.erase(5), "delete 1; delete 5 out of range now");
    check(shown(d) ==
              "1 [alice] Pancakes need eggs and flour.|2 [dave] Serve with maple syrup.|"
              "3 [alice] Cook five minutes per side.|4 [carol] End.|", "after edits");
    check(d.numberOf(2) == 2 && d.numberOf(4) == 0, "numberOf after delete");
    check(d.editCount() == 7, "7 edit commands staged (refused ones do not count)");
    check(d.savedLineCount() == 0, "nothing saved yet");

    DynArray<string> names;
    DynArray<int> counts;
    d.authors(names, counts);
    check(names.size() == 3 && names.get(0) == "alice" && counts.get(0) == 2 &&
              names.get(1) == "dave" && names.get(2) == "carol", "authors in first-seen order");
}

static void testSaveAndDiscard() {
    CommitDag dag;
    int nextLineId = 1;
    Document d(1, dag, nextLineId, 1);
    check(!d.hasChanges() && d.save(2) == nullptr, "nothing to save");
    d.add("alice", "a");
    d.add("bob", "b");
    Commit* c2 = d.save(3);
    check(c2 != nullptr && c2->name() == "c2" && d.head() == c2, "save -> c2");
    check(c2->parentCount == 1 && c2->parents[0]->name() == "c1", "c2's parent is c1");
    check(opsText(c2->ops) == "I1@0 I2@1 ", "c2 ops");
    check(c2->lineCount == 2 && c2->tick == 3 && c2->fileId == 1, "c2 fields");
    check(savedShown(d) == "1 [alice] a|2 [bob] b|" && d.editCount() == 0, "saved text");
    check(c2->filter->mightContain("a") && c2->filter->mightContain("b"), "filter has tokens");

    //staged edits, then discard
    d.edit(1, "carol", "changed");
    d.erase(2);
    d.add("carol", "new");
    check(d.hasChanges(), "has changes");
    check(d.discard() == 3, "discard reports 3 edits");
    check(shown(d) == "1 [alice] a|2 [bob] b|" && !d.hasChanges(), "discard restores saved");
    check(nextLineId == 4, "LineIDs are never reused, even after discard");

    //spec 5.4: every staged op is kept, even an add then a delete of that line
    d.add("x", "temp");
    d.erase(3);
    check(d.hasChanges() && d.editCount() == 2, "add + delete is 2 staged ops");
    check(opsText(d.stagedOps()) == "I4@2 D4 " && d.stagedOps().get(1).afterLineId == 2,
          "DeleteLine records prevLineID L2");
    check(d.discard() == 2 && shown(d) == "1 [alice] a|2 [bob] b|", "discard undoes both");

    //discard inverts newest first: undo the delete (re-insert after prevLineID),
    //then undo the edit (spec 5.4 example)
    d.edit(1, "dave", "A2");
    d.erase(1);
    d.insert(1, "eve", "top");
    check(shown(d) == "1 [eve] top|2 [bob] b|", "three staged ops");
    check(d.discard() == 3 && shown(d) == "1 [alice] a|2 [bob] b|", "inverse replay restores c2");

    //two-step save: the staging queue becomes the commit's ops, as typed
    d.edit(2, "carol", "B");
    d.edit(2, "carol", "BB");
    DynArray<Op> ops;
    d.pendingOps(ops);
    check(opsText(ops) == "E2 E2 " && d.head() == c2, "pendingOps changes nothing");
    check(ops.get(1).oldText == "B" && ops.get(1).oldAuthor == "carol", "second edit's old text");
    Commit* c3 = d.commitOps(ops, 6);
    check(c3->name() == "c3" && c3->parents[0] == c2 && savedShown(d) == "1 [alice] a|2 [carol] BB|",
          "commitOps");
    check(d.editCount() == 0, "queue empty after save");
    check(c3->filter->mightContain("a") && c3->filter->mightContain("b"),
          "c3's filter still has c2's tokens (copied)");
}

static void testFork() {
    CommitDag dag;
    int nextLineId = 1;
    Document* recipes = new Document(1, dag, nextLineId, 1);
    recipes->add("alice", "one");
    recipes->add("bob", "two");
    recipes->save(2);
    recipes->add("alice", "staged, not saved");

    Document* vegan = new Document(2, *recipes);
    check(vegan->head() == recipes->head(), "fork shares the head commit");
    check(vegan->head()->refs == 2, "head has two references");
    check(shown(*vegan) == "1 [alice] one|2 [bob] two|", "fork copies saved text only");
    check(vegan->numberOf(1) == 1 && vegan->numberOf(2) == 2, "same LineIDs");
    check(vegan->fileId() == 2, "new FileID");

    vegan->edit(2, "carol", "TWO");
    vegan->save(3);
    check(shown(*recipes) == "1 [alice] one|2 [bob] two|3 [alice] staged, not saved|",
          "source untouched");
    check(vegan->head()->parents[0] == recipes->head(), "fork's commit grows from the shared one");
    delete recipes;
    check(shown(*vegan) == "1 [alice] one|2 [carol] TWO|", "fork outlives its source");
    delete vegan;
    check(dag.liveCount() == 0, "every commit freed once both documents are gone");
}

// Many random edits, checked against a plain array model after every step.
static void testRandomAgainstModel() {
    CommitDag dag;
    int nextLineId = 1;
    Document d(1, dag, nextLineId, 1);
    DynArray<int> model;  // LineIDs in order
    DynArray<int> savedModel;
    unsigned int seed = 12345;
    bool ok = true;
    for (int step = 0; step < 3000 && ok; step++) {
        seed = seed * 1103515245u + 12345u;
        int r = (int)((seed >> 8) % 100);
        int n = model.size();
        if (r < 40 || n == 0) {
            int at = (int)((seed >> 4) % (n + 1)) + 1;
            int id = d.insert(at, "a", "t" + to_string(step));
            model.add(0);
            for (int i = model.size() - 1; i >= at; i--) {
                model.set(i, model.get(i - 1));
            }
            model.set(at - 1, id);
        } else if (r < 60) {
            int at = (int)((seed >> 4) % n) + 1;
            d.edit(at, "b", "e" + to_string(step));
        } else if (r < 85) {
            int at = (int)((seed >> 4) % n) + 1;
            d.erase(at);
            for (int i = at - 1; i + 1 < model.size(); i++) {
                model.set(i, model.get(i + 1));
            }
            model.remove();
        } else if (r < 95) {
            d.save(step);
            savedModel = model;
        } else {
            d.discard();
            model = savedModel;
        }
        if (d.lineCount() != model.size()) {
            ok = false;
            break;
        }
        for (int i = 0; i < model.size(); i++) {
            int id;
            string a;
            string t;
            d.line(i + 1, id, a, t);
            if (id != model.get(i)) {
                ok = false;
            }
        }
    }
    check(ok, "3000 random edits/saves/discards match the array model");

    //every commit rebuilt from its ops equals what was saved at the time
    d.save(5000);
    DocText rebuilt;
    dag.materialize(d.head(), rebuilt);
    check(idsOf(rebuilt) == idsOf(d.savedText()), "materialize(head) == saved text");
}

int main() {
    long long before = liveAllocations();
    testDocTextBasics();
    testDiffAndReplay();
    testEdits();
    testSaveAndDiscard();
    testFork();
    testRandomAgainstModel();
    long long leaked = liveAllocations() - before;
    check(leaked == 0, "no leaked allocations: " + to_string(leaked));
    cout << "document: " << passed << " passed, " << failed << " failed" << endl;
    return failed == 0 ? 0 : 1;
}
