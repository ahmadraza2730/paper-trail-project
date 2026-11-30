#pragma once

#include <string>
#include "foundation/DynArray.h"
#include "history/CommitDag.h"

class AncestorStamps
{
    private:
    DynArray<int> stamp;
    int counter;

    public:
    AncestorStamps();

    int stampAncestors(Commit* start, int idLimit, DynArray<Commit*>& reached, int alsoSeen,
            DynArray<Commit*>& common);

    int newTraversal();
    void mark(const Commit* commit, int traversal);

    bool reachedBy(const Commit* commit, int traversal) const;
};

struct CommonAncestorResult
{
    Commit* lca;
    DynArray<Commit*> aheadA;
    DynArray<Commit*> aheadB;
};

void lowestCommonAncestor(AncestorStamps& stamps, const CommitDag& dag, Commit* a, Commit* b,
        CommonAncestorResult& result);

void printLog(Commit* head);

bool printView(Commit* head, const std::string& commitName, const std::string& docName);

bool printCommon(AncestorStamps& stamps, const CommitDag& dag, Commit* headA,
        const std::string& nameA, Commit* headB, const std::string& nameB);
