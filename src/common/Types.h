#pragma once

#include <string>

enum OpType {
    OP_INSERT = 0,
    OP_DELETE = 1,
    OP_EDIT = 2
};

struct Op {
    OpType type = OP_INSERT;
    int lineId = 0;

    int afterLineId = 0;

    std::string author;
    std::string text;

    std::string oldAuthor;
    std::string oldText;
};
