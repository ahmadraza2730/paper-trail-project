#pragma once

#include <string>

const int OP_INSERT = 0;
const int OP_DELETE = 1;
const int OP_EDIT = 2;

struct Op {
    int type = OP_INSERT;
    int lineId = 0;

    int afterLineId = 0;

    std::string author;
    std::string text;

    std::string oldAuthor;
    std::string oldText;
};
