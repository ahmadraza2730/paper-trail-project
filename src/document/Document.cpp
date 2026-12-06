#include "document/Document.h"

using namespace std;

Document::Document(int fileId, CommitDag& commitDag, int& lineCounter, int tick) {
    file = fileId;
    dag = &commitDag;
    nextLineId = &lineCounter;
    headCommit = dag->createRoot(fileId, tick);
    dag->retain(headCommit);
}

Document::Document(int fileId, const Document& source) : saved(source.saved),
                                                          working(source.saved) {
    file = fileId;
    dag = source.dag;
    nextLineId = source.nextLineId;
    headCommit = source.headCommit;
    dag->retain(headCommit);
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
// Each edit is applied to the working text at once and its op is pushed on the
// staging queue, with everything needed to undo it (spec 5.3.3).

int Document::add(const string& author, const string& text) {
    return insert(working.lineCount() + 1, author, text);
}

int Document::insert(int n, const string& author, const string& text) {
    if (n < 1 || n > working.lineCount() + 1) {
        return -1;
    }
    int id = takeLineId();
    Op op;
    op.type = OP_INSERT;
    op.lineId = id;
    op.afterLineId = n > 1 ? working.at(n - 1)->lineId : 0;  //the anchor
    op.author = author;
    op.text = text;
    working.insertAt(n, id, author, text);
    staged.add(op);
    return id;
}

bool Document::edit(int n, const string& author, const string& text) {
    AvlNode* node = working.at(n);
    if (node == nullptr) {
        return false;
    }
    Op op;
    op.type = OP_EDIT;
    op.lineId = node->lineId;
    op.oldAuthor = node->author;
    op.oldText = node->text;
    op.author = author;
    op.text = text;
    node->author = author;
    node->text = text;
    staged.add(op);
    return true;
}

bool Document::erase(int n) {
    AvlNode* node = working.at(n);
    if (node == nullptr) {
        return false;
    }
    Op op;
    op.type = OP_DELETE;
    op.lineId = node->lineId;
    op.afterLineId = n > 1 ? working.at(n - 1)->lineId : 0;  //prevLineID
    op.oldAuthor = node->author;
    op.oldText = node->text;
    working.erase(node->lineId);
    staged.add(op);
    return true;
}

// ---------- save and discard ----------

bool Document::hasChanges() {
    return !staged.isEmpty();
}

int Document::editCount() const {
    return staged.size();
}

const DynArray<Op>& Document::stagedOps() const {
    return staged;
}

void Document::pendingOps(DynArray<Op>& ops) {
    for (int i = 0; i < staged.size(); i++) {
        ops.add(staged.get(i));
    }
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
    staged.clear();
    return commit;
}

Commit* Document::save(int tick) {
    if (staged.isEmpty()) {
        return nullptr;
    }
    DynArray<Op> ops;
    pendingOps(ops);
    return commitOps(ops, tick);
}

int Document::discard() {
    //iterate the queue backwards and apply each op's inverse
    int thrown = staged.size();
    for (int i = staged.size() - 1; i >= 0; i--) {
        const Op& op = staged.get(i);
        if (op.type == OP_INSERT) {
            working.erase(op.lineId);
        } else if (op.type == OP_DELETE) {
            working.insertAfter(op.afterLineId, op.lineId, op.oldAuthor, op.oldText);
        } else {
            working.edit(op.lineId, op.oldAuthor, op.oldText);
        }
    }
    staged.clear();
    return thrown;
}
