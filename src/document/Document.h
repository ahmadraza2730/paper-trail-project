#pragma once

#include <string>
#include "common/Types.h"
#include "document/DocText.h"
#include "foundation/DynArray.h"
#include "history/CommitDag.h"

class Document {
private:
    int file;
    CommitDag* dag;
    int* nextLineId;
    Commit* headCommit;
    DocText saved;
    DocText working;
    DynArray<Op> staged;
    int takeLineId();
    void moveHead(Commit* commit);

public:
    Document(int fileId, CommitDag& dag, int& nextLineId, int tick);
    Document(int fileId, const Document& source);
    ~Document();
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;

    int fileId() const;
    Commit* head() const;

    int lineCount();
    bool line(int n, int& lineId, std::string& author, std::string& text);
    int savedLineCount();
    bool savedLine(int n, int& lineId, std::string& author, std::string& text);
    int numberOf(int lineId);
    DocText& workingText();
    DocText& savedText();
    int byteSize();

    void authors(DynArray<std::string>& names, DynArray<int>& counts);

    int add(const std::string& author, const std::string& text);
    int insert(int n, const std::string& author, const std::string& text);
    bool edit(int n, const std::string& author, const std::string& text);
    bool erase(int n);

    bool hasChanges();
    int editCount() const;
    const DynArray<Op>& stagedOps() const;
    void pendingOps(DynArray<Op>& ops);
    Commit* commitOps(const DynArray<Op>& ops, int tick, Commit* second = nullptr);
    Commit* save(int tick);
    int discard();
};
