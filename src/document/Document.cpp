#include "document/Document.h"

using namespace std;

Document::Document(int fileId, CommitDag& commitDag, int& lineCounter, int tick) {
    file = fileId;
    dag = &commitDag;
    nextLineId = &lineCounter;
    headCommit = dag->createRoot(fileId, tick);
    dag->retain(headCommit);
    edits = 0;
}

Document::Document(int fileId, const Document& source) : saved(source.saved),
                                                          working(source.saved) {
    file = fileId;
    dag = source.dag;
    nextLineId = source.nextLineId;
    headCommit = source.headCommit;
    dag->retain(headCommit);
    edits = 0;
}

Document::~Document() {
    dag->release(headCommit);
}

int Document::takeLineId() {
    int id = *nextLineId;
    (*nextLineId)++;
    return id;
}

void Document::moveHead(Commit* commit) {
    dag->retain(commit);
    dag->release(headCommit);
    headCommit = commit;
}

int Document::fileId() const {
    return file;
}

Commit* Document::head() const {
    return headCommit;
}

// ---------- reading ----------

int Document::lineCount() {
    return working.lineCount();
}

static bool readLine(DocText& text, int n, int& lineId, string& author, string& line) {
    AvlNode* node = text.at(n);
    if (node == nullptr) {
        return false;
    }
    lineId = node->lineId;
    author = node->author;
    line = node->text;
    return true;
}

bool Document::line(int n, int& lineId, string& author, string& text) {
    return readLine(working, n, lineId, author, text);
}

int Document::savedLineCount() {
    return saved.lineCount();
}

bool Document::savedLine(int n, int& lineId, string& author, string& text) {
    return readLine(saved, n, lineId, author, text);
}

int Document::numberOf(int lineId) {
    return working.numberOf(lineId);
}

DocText& Document::workingText() {
    return working;
}

DocText& Document::savedText() {
    return saved;
}

int Document::byteSize() {
    return working.byteSize();
}

void Document::authors(DynArray<string>& names, DynArray<int>& counts) {
    int n = working.lineCount();
    for (int k = 1; k <= n; k++) {
        const string& author = working.at(k)->author;
        int found = -1;
        for (int i = 0; i < names.size(); i++) {
            if (names.get(i) == author) {
                found = i;
                break;
            }
        }
        if (found == -1) {
            names.add(author);
            counts.add(1);
        } else {
            counts.set(found, counts.get(found) + 1);
        }
    }
}

// ---------- edits ----------

int Document::add(const string& author, const string& text) {
    int id = takeLineId();
    working.insertAt(working.lineCount() + 1, id, author, text);
    edits++;
    return id;
}

int Document::insert(int n, const string& author, const string& text) {
    if (n < 1 || n > working.lineCount() + 1) {
        return -1;
    }
    int id = takeLineId();
    working.insertAt(n, id, author, text);
    edits++;
    return id;
}

bool Document::edit(int n, const string& author, const string& text) {
    AvlNode* node = working.at(n);
    if (node == nullptr) {
        return false;
    }
    node->author = author;
    node->text = text;
    edits++;
    return true;
}

bool Document::erase(int n) {
    AvlNode* node = working.at(n);
    if (node == nullptr) {
        return false;
    }
    working.erase(node->lineId);
    edits++;
    return true;
}

// ---------- save and discard ----------

bool Document::hasChanges() {
    DynArray<Op> ops;
    diffTexts(saved, working, ops);
    return !ops.isEmpty();
}

int Document::editCount() const {
    return edits;
}

void Document::pendingOps(DynArray<Op>& ops) {
    diffTexts(saved, working, ops);
}

Commit* Document::commitOps(const DynArray<Op>& ops, int tick, Commit* second) {
    //(1) replay the ops on the saved text
    for (int i = 0; i < ops.size(); i++) {
        saved.apply(ops.get(i));
    }
    //(2) make the commit and move the head to it
    Commit* commit = dag->createCommit(headCommit, second, ops, saved.lineCount(), file, tick);
    moveHead(commit);
    //(3) working is the saved text now; for a plain save it already was
    working = saved;
    edits = 0;
    return commit;
}

Commit* Document::save(int tick) {
    DynArray<Op> ops;
    pendingOps(ops);
    if (ops.isEmpty()) {
        return nullptr;
    }
    return commitOps(ops, tick);
}

int Document::discard() {
    int thrown = edits;
    working = saved;
    edits = 0;
    return thrown;
}
