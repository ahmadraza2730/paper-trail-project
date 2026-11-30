#include "testing/Checker.h"
#include "foundation/Tokenizer.h"

using namespace std;

static bool failWith(InvariantFailure& fail, const string& name, const string& detail) {
    fail.name = name;
    fail.detail = detail;
    return false;
}

// ---------- document text ----------

bool checkText(DocText& text, const string& docName, const string& which, InvariantFailure& fail) {
    string name;
    string detail;
    if (!text.validate(name, detail)) {
        return failWith(fail, name, docName + which + ", " + detail);
    }
    return true;
}

// ---------- commit DAG ----------

bool checkDag(const CommitDag& dag, const DynArray<Commit*>& heads,
              const DynArray<string>& headOwners, InvariantFailure& fail) {
    int limit = dag.idLimit();
    DynArray<int> children;
    DynArray<int> headCount;
    for (int i = 0; i < limit; i++) {
        children.add(0);
        headCount.add(0);
    }

    //(1) every head is a live commit
    for (int i = 0; i < heads.size(); i++) {
        Commit* head = heads.get(i);
        if (head == nullptr || dag.find(head->id) != head) {
            return failWith(fail, "dag-head", headOwners.get(i) + " has a head that does not exist");
        }
        headCount.set(head->id, headCount.get(head->id) + 1);
    }

    //(2) parents: alive, older (so no cycle can exist), depth = 1 + larger parent depth
    int alive = 0;
    for (int id = 1; id < limit; id++) {
        Commit* c = dag.find(id);
        if (c == nullptr) {
            continue;
        }
        alive++;
        int expectedDepth = 0;
        for (int p = 0; p < c->parentCount; p++) {
            Commit* parent = c->parents[p];
            if (parent == nullptr || dag.find(parent->id) != parent) {
                return failWith(fail, "dag-parent", c->name() + " points at a freed parent");
            }
            if (parent->id >= c->id) {
                return failWith(fail, "dag-cycle",
                                c->name() + " has parent " + parent->name() + " that is not older");
            }
            children.set(parent->id, children.get(parent->id) + 1);
            if (parent->depth + 1 > expectedDepth) {
                expectedDepth = parent->depth + 1;
            }
        }
        if (c->depth != expectedDepth) {
            return failWith(fail, "dag-depth",
                            c->name() + " has depth " + to_string(c->depth) + ", expected " +
                                to_string(expectedDepth));
        }
    }
    if (alive != dag.liveCount()) {
        return failWith(fail, "dag-refcount",
                        to_string(alive) + " commits found, DAG counts " + to_string(dag.liveCount()));
    }

    //(3) reference count = child commits + document heads
    for (int id = 1; id < limit; id++) {
        Commit* c = dag.find(id);
        if (c == nullptr) {
            continue;
        }
        int expected = children.get(id) + headCount.get(id);
        if (c->refs != expected) {
            return failWith(fail, "dag-refcount",
                            c->name() + " has refs " + to_string(c->refs) + ", expected " +
                                to_string(expected) + " (" + to_string(children.get(id)) +
                                " children + " + to_string(headCount.get(id)) + " heads)");
        }
    }
    return true;
}

bool checkHistory(const CommitDag& dag, Commit* head, DocText& saved, const string& docName,
                  InvariantFailure& fail) {
    DocText replay;
    dag.materialize(head, replay);
    if (replay.lineCount() != saved.lineCount()) {
        return failWith(fail, "saved-history",
                        docName + ", saved text has " + to_string(saved.lineCount()) +
                            " lines, replay of " + head->name() + " has " +
                            to_string(replay.lineCount()));
    }
    for (int n = 1; n <= saved.lineCount(); n++) {
        AvlNode* a = saved.at(n);
        AvlNode* b = replay.at(n);
        if (a->lineId != b->lineId || a->text != b->text || a->author != b->author) {
            return failWith(fail, "saved-history",
                            docName + ", line " + to_string(n) + " differs from the replay of " +
                                head->name());
        }
    }
    return true;
}

bool checkHeadFilter(Commit* head, DocText& saved, const string& docName, InvariantFailure& fail) {
    for (int n = 1; n <= saved.lineCount(); n++) {
        DynArray<string> tokens = tokenize(saved.at(n)->text);
        for (int i = 0; i < tokens.size(); i++) {
            if (!head->filter->mightContain(tokens.get(i))) {
                return failWith(fail, "bloom-false-negative",
                                docName + ", \"" + tokens.get(i) + "\" is not in the filter of " +
                                    head->name());
            }
        }
    }
    return true;
}

// ---------- word index ----------

static void countPostings(const DynArray<SearchPosting>& postings, void* context) {
    *(int*)context += postings.size();
}

static bool hasPosting(const DynArray<SearchPosting>* list, int file, int line) {
    if (list == nullptr) {
        return false;
    }
    for (int i = 0; i < list->size(); i++) {
        if (list->get(i).file == file && list->get(i).line == line) {
            return true;
        }
    }
    return false;
}

bool checkIndex(const BPlusTree& index, const DynArray<int>& files,
                const DynArray<DocText*>& savedTexts, InvariantFailure& fail) {
    string why;
    if (!index.validate(why)) {
        return failWith(fail, "bplus-tree", why);
    }
    //(1) every posting the saved text needs is there
    int expected = 0;
    for (int d = 0; d < files.size(); d++) {
        DocText* text = savedTexts.get(d);
        for (int n = 1; n <= text->lineCount(); n++) {
            AvlNode* line = text->at(n);
            DynArray<string> tokens = tokenize(line->text);
            for (int i = 0; i < tokens.size(); i++) {
                bool repeat = false;
                for (int j = 0; j < i; j++) {
                    if (tokens.get(j) == tokens.get(i)) {
                        repeat = true;
                        break;
                    }
                }
                if (repeat) {
                    continue;  //one posting per distinct token of a line
                }
                expected++;
                if (!hasPosting(index.find(tokens.get(i)), files.get(d), line->lineId)) {
                    return failWith(fail, "index-posting",
                                    "\"" + tokens.get(i) + "\" has no posting (F" +
                                        to_string(files.get(d)) + ", L" +
                                        to_string(line->lineId) + ")");
                }
            }
        }
    }
    //(2) and nothing else: the totals match
    int actual = 0;
    index.scanPrefix("", countPostings, &actual);
    if (actual != expected) {
        return failWith(fail, "index-posting",
                        "the index has " + to_string(actual) + " postings, the saved text needs " +
                            to_string(expected));
    }
    return true;
}

// ---------- graphs and blocklist ----------

bool checkGraphs(const LinkGraphs& graphs, const GraphDocuments& docs, InvariantFailure& fail) {
    LinkGraphs fresh;
    fresh.rebuild(docs);
    string why;
    if (!graphs.sameAs(fresh, docs, why)) {
        return failWith(fail, "link-graph", why);
    }
    if (graphs.embedHasCycle(docs)) {
        return failWith(fail, "embed-cycle", "the embed graph has a cycle");
    }
    return true;
}

bool checkBlocklist(const Blocklist& blocklist, InvariantFailure& fail) {
    string why;
    if (!blocklist.validate(why)) {
        return failWith(fail, "blocklist", why);
    }
    return true;
}
