#include "document/AvlTree.h"

using namespace std;

AvlTree::AvlTree() {
    root = nullptr;
}

AvlTree::~AvlTree() {
    freeNode(root);
}

AvlNode* AvlTree::newNode(int lineId, const string& text, const string& author) {
    AvlNode* node = new AvlNode;
    node->lineId = lineId;
    node->text = text;
    node->author = author;
    node->left = nullptr;
    node->right = nullptr;
    node->parent = nullptr;
    node->height = 1;
    node->size = 1;
    return node;
}

void AvlTree::freeNode(AvlNode* node) {
    if (node == nullptr) {
        return;
    }
    freeNode(node->left);
    freeNode(node->right);
    delete node;
}

int AvlTree::height(AvlNode* node) {
    if (node == nullptr) {
        return 0;
    }
    return node->height;
}

int AvlTree::size(AvlNode* node) {
    if (node == nullptr) {
        return 0;
    }
    return node->size;
}

void AvlTree::update(AvlNode* node) {
    int leftHeight = height(node->left);
    int rightHeight = height(node->right);
    if (leftHeight > rightHeight) {
        node->height = leftHeight + 1;
    } else {
        node->height = rightHeight + 1;
    }
    node->size = size(node->left) + size(node->right) + 1;
}

void AvlTree::rotateLeft(AvlNode* node) {
    AvlNode* child = node->right;
    node->right = child->left;
    if (child->left != nullptr) {
        child->left->parent = node;
    }
    child->parent = node->parent;
    if (node->parent == nullptr) {
        root = child;
    } else if (node->parent->left == node) {
        node->parent->left = child;
    } else {
        node->parent->right = child;
    }
    child->left = node;
    node->parent = child;
    update(node);
    update(child);
}

void AvlTree::rotateRight(AvlNode* node) {
    AvlNode* child = node->left;
    node->left = child->right;
    if (child->right != nullptr) {
        child->right->parent = node;
    }
    child->parent = node->parent;
    if (node->parent == nullptr) {
        root = child;
    } else if (node->parent->left == node) {
        node->parent->left = child;
    } else {
        node->parent->right = child;
    }
    child->right = node;
    node->parent = child;
    update(node);
    update(child);
}

AvlNode* AvlTree::rebalance(AvlNode* node) {
    update(node);
    int balance = height(node->left) - height(node->right);
    if (balance > 1) {
        if (height(node->left->left) < height(node->left->right)) {
            rotateLeft(node->left);
        }
        rotateRight(node);
        return node->parent;
    }
    if (balance < -1) {
        if (height(node->right->right) < height(node->right->left)) {
            rotateRight(node->right);
        }
        rotateLeft(node);
        return node->parent;
    }
    return node;
}

void AvlTree::fixUp(AvlNode* node) {
    while (node != nullptr) {
        node = rebalance(node);
        node = node->parent;
    }
}

int AvlTree::lineCount() {
    return size(root);
}

AvlNode* AvlTree::insert(AvlNode* anchor, int lineId, const string& text, const string& author) {
    AvlNode* node = newNode(lineId, text, author);
    if (root == nullptr) {
        root = node;
        return node;
    }
    AvlNode* parent;
    if (anchor == nullptr) {
        parent = root;
        while (parent->left != nullptr) {
            parent = parent->left;
        }
        parent->left = node;
    } else if (anchor->right == nullptr) {
        parent = anchor;
        parent->right = node;
    } else {
        parent = anchor->right;
        while (parent->left != nullptr) {
            parent = parent->left;
        }
        parent->left = node;
    }
    node->parent = parent;
    fixUp(parent);
    return node;
}

AvlNode* AvlTree::select(int k) {
    AvlNode* node = root;
    while (node != nullptr) {
        int leftSize = size(node->left);
        if (k == leftSize + 1) {
            return node;
        }
        if (k <= leftSize) {
            node = node->left;
        } else {
            k = k - leftSize - 1;
            node = node->right;
        }
    }
    return nullptr;
}

int AvlTree::rank(AvlNode* node) {
    int result = size(node->left) + 1;
    while (node->parent != nullptr) {
        if (node->parent->right == node) {
            result = result + size(node->parent->left) + 1;
        }
        node = node->parent;
    }
    return result;
}

void AvlTree::replaceChild(AvlNode* parent, AvlNode* oldChild, AvlNode* newChild) {
    if (parent == nullptr) {
        root = newChild;
    } else if (parent->left == oldChild) {
        parent->left = newChild;
    } else {
        parent->right = newChild;
    }
    if (newChild != nullptr) {
        newChild->parent = parent;
    }
}

void AvlTree::erase(AvlNode* node) {
    AvlNode* start;
    if (node->left == nullptr || node->right == nullptr) {
        AvlNode* child = node->left;
        if (child == nullptr) {
            child = node->right;
        }
        start = node->parent;
        replaceChild(node->parent, node, child);
    } else {
        AvlNode* next = node->right;
        while (next->left != nullptr) {
            next = next->left;
        }
        if (next->parent == node) {
            start = next;
        } else {
            start = next->parent;
            replaceChild(next->parent, next, next->right);
            next->right = node->right;
            next->right->parent = next;
        }
        replaceChild(node->parent, node, next);
        next->left = node->left;
        next->left->parent = next;
    }
    delete node;
    fixUp(start);
}

AvlNode* AvlTree::copyNode(AvlNode* node, AvlNode* parent) {
    if (node == nullptr) {
        return nullptr;
    }
    AvlNode* copy = newNode(node->lineId, node->text, node->author);
    copy->height = node->height;
    copy->size = node->size;
    copy->parent = parent;
    copy->left = copyNode(node->left, copy);
    copy->right = copyNode(node->right, copy);
    return copy;
}

AvlTree::AvlTree(const AvlTree& other) {
    root = copyNode(other.root, nullptr);
}

AvlTree& AvlTree::operator=(const AvlTree& other) {
    if (this == &other) {
        return *this;
    }
    freeNode(root);
    root = copyNode(other.root, nullptr);
    return *this;
}

// ---------- invariant checker ----------

// Checks the subtree under node and returns its real height and size in
// outHeight / outSize. Recursion depth is the tree height, O(log N).
static bool checkSubtree(const AvlNode* node, const AvlNode* parent, int& outHeight, int& outSize,
                         string& name, int& badLineId, int& detail) {
    if (node == nullptr) {
        outHeight = 0;
        outSize = 0;
        return true;
    }
    if (node->parent != parent) {
        name = "avl-parent";
        badLineId = node->lineId;
        detail = 0;
        return false;
    }
    int lh, ls, rh, rs;
    if (!checkSubtree(node->left, node, lh, ls, name, badLineId, detail) ||
        !checkSubtree(node->right, node, rh, rs, name, badLineId, detail)) {
        return false;
    }
    outHeight = (lh > rh ? lh : rh) + 1;
    outSize = ls + rs + 1;
    if (node->height != outHeight) {
        name = "avl-height";
        badLineId = node->lineId;
        detail = node->height;
        return false;
    }
    if (node->size != outSize) {
        name = "avl-size";
        badLineId = node->lineId;
        detail = node->size;
        return false;
    }
    int balance = lh - rh;
    if (balance > 1 || balance < -1) {
        name = "avl-balance";
        badLineId = node->lineId;
        detail = balance;
        return false;
    }
    return true;
}

bool AvlTree::validate(string& name, int& badLineId, int& detail) const {
    int h, s;
    return checkSubtree(root, nullptr, h, s, name, badLineId, detail);
}
