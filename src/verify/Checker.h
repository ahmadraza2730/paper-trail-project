#pragma once

#include <string>
#include "document/DocText.h"
#include "filters/Blocklist.h"
#include "foundation/DynArray.h"
#include "graph/DocGraph.h"
#include "history/CommitDag.h"
#include "search/BPlusTree.h"

struct InvariantFailure
{
    std::string name;
    std::string detail;
};

bool checkText(DocText& text,const std::string& docName,const std::string& which,
        InvariantFailure& fail);

bool checkDag(const CommitDag& dag,const DynArray<Commit*>& heads,
        const DynArray<std::string>& headOwners,InvariantFailure& fail);

bool checkHistory(const CommitDag& dag,Commit* head,DocText& saved,const std::string& docName,
        InvariantFailure& fail);

bool checkHeadFilter(Commit* head,DocText& saved,const std::string& docName,
        InvariantFailure& fail);

bool checkIndex(const BPlusTree& index,const DynArray<int>& files,
        const DynArray<DocText*>& savedTexts,InvariantFailure& fail);

bool failWith(InvariantFailure& fail,const std::string& name,const std::string& detail);

template <class Docs>
bool checkGraphs(const LinkGraphs& graphs,const Docs& docs,InvariantFailure& fail)
{
    LinkGraphs fresh;
    fresh.rebuild(docs);
    std::string why;
    if (!graphs.sameAs(fresh,docs,why))
    {
        return failWith(fail, "link-graph",why);
    }
    if (graphs.embedHasCycle(docs))
    {
        return failWith(fail, "embed-cycle", "the embed graph has a cycle");
    }
    return true;
}

bool checkBlocklist(const Blocklist& blocklist,InvariantFailure& fail);
