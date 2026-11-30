#pragma once

#include <string>
#include "common/Types.h"
#include "document/AvlTree.h"
#include "foundation/DynArray.h"
#include "foundation/HashMap.h"

// The text of a document at one moment: an ordered list of lines.
//
// Two structures work together:
//   - Hassaan's AvlTree keeps the lines in order. Every node knows the size of
//     its subtree, so "line number n" (select) and "what number is this line"
//     (rank) are O(log n), and inserting or erasing in the middle is O(log n).
//   - A hash map LineID -> AvlNode* finds a line by its LineID in O(1).
//     Save, merge and history replay all name lines by LineID, never by number.
//
// A Document holds two of these: the saved text (the head commit) and the
// working text (saved text plus the staged edits).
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
    // Line number n (1-based), or nullptr if there is no such line.
    AvlNode* at(int n);
    // The line with this LineID, or nullptr.
    AvlNode* find(int lineId);
    // Current line number of a LineID, or 0 if the line is not here.
    int numberOf(int lineId);

    // Adds a line right after the line afterLineId (0 = it becomes line 1).
    // Returns nullptr and changes nothing if afterLineId is not here or
    // lineId already is.
    AvlNode* insertAfter(int afterLineId, int lineId, const std::string& author,
                         const std::string& text);
    // Adds a line so that it becomes line n (1 <= n <= lineCount() + 1).
    AvlNode* insertAt(int n, int lineId, const std::string& author, const std::string& text);
    bool edit(int lineId, const std::string& author, const std::string& text);
    bool erase(int lineId);
    void clear();

    // Replays one saved op. Returns false if it does not fit this text.
    bool apply(const Op& op);

    // Sum of the line lengths plus one newline per line.
    int byteSize();

    // For the invariant checker: the AVL tree is valid (see AvlTree::validate)
    // and the LineID map holds exactly the tree's lines (name "lineid-map").
    // On a break sets name and a short detail.
    bool validate(std::string& name, std::string& detail);
};

// The ops that turn `from` into `to`. Both must keep their shared lines in
// the same relative order (edits never move lines, so this always holds).
// Order of the result: every OP_DELETE first (in `from` order), then the
// inserts and edits in `to` order. Replaying them on `from` gives `to`.
void diffTexts(DocText& from, DocText& to, DynArray<Op>& ops);
