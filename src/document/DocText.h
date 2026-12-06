#pragma once

#include <string>
#include "common/Types.h"
#include "document/AvlTree.h"
#include "foundation/DynArray.h"
#include "foundation/HashMap.h"

class DocText {
private:
    AvlTree tree;
    HashMap<int, AvlNode*> index;
    void rebuildIndex();

public:
    DocText();
    DocText(const DocText& other);
    DocText& operator=(const DocText& other);

    int lineCount();
    AvlNode* at(int n);
    AvlNode* find(int lineId);
    int numberOf(int lineId);

    AvlNode* insertAfter(int afterLineId, int lineId, const std::string& author,
                         const std::string& text);
    AvlNode* insertAt(int n, int lineId, const std::string& author, const std::string& text);
    bool edit(int lineId, const std::string& author, const std::string& text);
    bool erase(int lineId);
    void clear();

    bool apply(const Op& op);

    int byteSize();

    bool validate(std::string& name, std::string& detail);
};

void diffTexts(DocText& from, DocText& to, DynArray<Op>& ops);
