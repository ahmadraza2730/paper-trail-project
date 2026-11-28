#pragma once

#include <string>

struct AvlNode {
    int lineId;
    std::string text;
    std::string author;
    AvlNode* left;
    AvlNode* right;
    AvlNode* parent;
    int height;
    int size;
};

class AvlTree {
private:
    AvlNode* root;
    AvlNode* newNode(int lineId, const std::string& text, const std::string& author);
    void freeNode(AvlNode* node);
    int height(AvlNode* node);
    int size(AvlNode* node);
    void update(AvlNode* node);
    void rotateLeft(AvlNode* node);
    void rotateRight(AvlNode* node);
    AvlNode* rebalance(AvlNode* node);
    void fixUp(AvlNode* node);
    void replaceChild(AvlNode* parent, AvlNode* oldChild, AvlNode* newChild);
    AvlNode* copyNode(AvlNode* node, AvlNode* parent);

public:
    AvlTree();
    ~AvlTree();
    AvlTree(const AvlTree& other);
    AvlTree& operator=(const AvlTree& other);
    int lineCount();
    AvlNode* insert(AvlNode* anchor, int lineId, const std::string& text, const std::string& author);
    AvlNode* select(int k);
    int rank(AvlNode* node);
    void erase(AvlNode* node);
};
