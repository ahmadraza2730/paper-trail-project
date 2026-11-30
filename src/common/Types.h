#pragma once

#include <string>

// Shared types used by the document, history, search and graph code.
//
// Every line ever created gets a LineID from one global counter. A LineID
// never changes and is never reused: editing a line keeps its LineID, and a
// fork copies the lines with the same LineIDs. That is what lets save, merge,
// search postings (FileID, LineID) and history all talk about "the same line".

// The three kinds of saved change (Section 3.4 of the spec: InsertLine,
// DeleteLine, EditLine).
enum OpType {
    OP_INSERT = 0,
    OP_DELETE = 1,
    OP_EDIT = 2
};

// One saved change to one line. A commit stores the list of Ops that turn
// its first parent's text into its own text.
struct Op {
    OpType type = OP_INSERT;
    int lineId = 0;

    // OP_INSERT only: the LineID of the line the new line goes right after,
    // or 0 if the new line becomes line 1.
    int afterLineId = 0;

    // OP_INSERT and OP_EDIT: the line after the change.
    std::string author;
    std::string text;

    // OP_DELETE and OP_EDIT: the line before the change. Kept so search and
    // the link graphs can remove what the old text added.
    std::string oldAuthor;
    std::string oldText;
};
