#include "document/DocText.h"

using namespace std;

DocText::DocText() {
}

DocText::DocText(const DocText& other) : tree(other.tree) {
    rebuildIndex();
}

DocText& DocText::operator=(const DocText& other) {
    if (this == &other) {
        return *this;
    }
    tree = other.tree;
    rebuildIndex();
    return *this;
}

//the tree was copied node by node, so every pointer in the map is new
void DocText::rebuildIndex() {
    index = HashMap<int, AvlNode*>();
    int n = tree.lineCount();
    for (int k = 1; k <= n; k++) {
        AvlNode* node = tree.select(k);
        index.put(node->lineId, node);
    }
}

int DocText::lineCount() {
    return tree.lineCount();
}

AvlNode* DocText::at(int n) {
    if (n < 1 || n > tree.lineCount()) {
        return nullptr;
    }
    return tree.select(n);
}

AvlNode* DocText::find(int lineId) {
    if (!index.contains(lineId)) {
        return nullptr;
    }
    return index.get(lineId);
}

int DocText::numberOf(int lineId) {
    AvlNode* node = find(lineId);
    if (node == nullptr) {
        return 0;
    }
    return tree.rank(node);
}

AvlNode* DocText::insertAfter(int afterLineId, int lineId, const string& author,
                              const string& text) {
    if (index.contains(lineId)) {
        return nullptr;
    }
    AvlNode* anchor = nullptr;
    if (afterLineId != 0) {
        anchor = find(afterLineId);
        if (anchor == nullptr) {
            return nullptr;
        }
    }
    AvlNode* node = tree.insert(anchor, lineId, text, author);
    index.put(lineId, node);
    return node;
}

AvlNode* DocText::insertAt(int n, int lineId, const string& author, const string& text) {
    if (n < 1 || n > tree.lineCount() + 1 || index.contains(lineId)) {
        return nullptr;
    }
    //the new line goes right after the current line n-1
    AvlNode* anchor = nullptr;
    if (n > 1) {
        anchor = tree.select(n - 1);
    }
    AvlNode* node = tree.insert(anchor, lineId, text, author);
    index.put(lineId, node);
    return node;
}

bool DocText::edit(int lineId, const string& author, const string& text) {
    AvlNode* node = find(lineId);
    if (node == nullptr) {
        return false;
    }
    node->author = author;
    node->text = text;
    return true;
}

bool DocText::erase(int lineId) {
    AvlNode* node = find(lineId);
    if (node == nullptr) {
        return false;
    }
    index.remove(lineId);
    tree.erase(node);
    return true;
}

void DocText::clear() {
    tree = AvlTree();
    index = HashMap<int, AvlNode*>();
}

bool DocText::apply(const Op& op) {
    if (op.type == OP_INSERT) {
        return insertAfter(op.afterLineId, op.lineId, op.author, op.text) != nullptr;
    }
    if (op.type == OP_DELETE) {
        return erase(op.lineId);
    }
    return edit(op.lineId, op.author, op.text);
}

int DocText::byteSize() {
    int total = 0;
    int n = tree.lineCount();
    for (int k = 1; k <= n; k++) {
        total += (int)tree.select(k)->text.length() + 1;
    }
    return total;
}

void diffTexts(DocText& from, DocText& to, DynArray<Op>& ops) {
    //(1) lines of `from` that are gone from `to`
    int fromCount = from.lineCount();
    for (int k = 1; k <= fromCount; k++) {
        AvlNode* old = from.at(k);
        if (to.find(old->lineId) == nullptr) {
            Op op;
            op.type = OP_DELETE;
            op.lineId = old->lineId;
            op.oldAuthor = old->author;
            op.oldText = old->text;
            ops.add(op);
        }
    }
    //(2) walk `to` in order: new lines are inserts after the previous line,
    //lines whose author or text changed are edits
    int previous = 0;
    int toCount = to.lineCount();
    for (int k = 1; k <= toCount; k++) {
        AvlNode* now = to.at(k);
        AvlNode* old = from.find(now->lineId);
        if (old == nullptr) {
            Op op;
            op.type = OP_INSERT;
            op.lineId = now->lineId;
            op.afterLineId = previous;
            op.author = now->author;
            op.text = now->text;
            ops.add(op);
        } else if (old->text != now->text || old->author != now->author) {
            Op op;
            op.type = OP_EDIT;
            op.lineId = now->lineId;
            op.author = now->author;
            op.text = now->text;
            op.oldAuthor = old->author;
            op.oldText = old->text;
            ops.add(op);
        }
        previous = now->lineId;
    }
}
