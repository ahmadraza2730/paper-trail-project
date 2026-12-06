#pragma once

#include <string>
#include "common/Types.h"
#include "foundation/DynArray.h"
#include "filters/BloomFilter.h"

class DocText;

struct Commit {
    int id;
    int fileId;
    int tick;
    int depth;
    Commit* parents[2];
    int parentCount;
    DynArray<Op> ops;
    BloomFilter* filter;
    int lineCount;
    int refs;

    std::string name() const { return "c" + std::to_string(id); }
};

class CommitDag {
private:
    DynArray<Commit*> byId;
    int alive;
    Commit* make(int fileId, int tick);
    void destroy(Commit* commit);

public:
    CommitDag();
    ~CommitDag();
    CommitDag(const CommitDag&) = delete;
    CommitDag& operator=(const CommitDag&) = delete;

    Commit* createRoot(int fileId, int tick);

    Commit* createCommit(Commit* first, Commit* second, const DynArray<Op>& ops, int lineCount,
                         int fileId, int tick);

    void retain(Commit* commit);
    void release(Commit* commit);

    Commit* find(int id) const;
    Commit* findByName(const std::string& name) const;

    int idLimit() const;
    int liveCount() const;

    void materialize(Commit* commit, DocText& out) const;

    void markAncestors(Commit* commit, DynArray<bool>& marks) const;

    bool isAncestor(Commit* ancestor, Commit* commit) const;
};
