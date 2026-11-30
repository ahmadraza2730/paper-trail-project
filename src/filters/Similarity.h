#pragma once

#include <string>
#include "foundation/DynArray.h"
#include "foundation/HashMap.h"
#include "filters/BloomFilter.h"

typedef bool (*CommonAncestorFn)(int fileIdA, int fileIdB, std::string& commitName, void* context);

struct SimilarityDoc
{
    int fileId;
    std::string name;
    DynArray<std::string> shingles;
    HashMap<std::string, bool>* exact;
    BloomFilter* filter;
};

struct Score
{
    int hits;
    int total;
};

struct SimilarPair
{
    int a;
    int b;
    Score bloom;
    Score exact;
    int visit;

    bool operator<(const SimilarPair& other) const;
};

DynArray<std::string> makeShingles(const DynArray<std::string>& lines);

int percentOf(const Score& s);

DynArray<SimilarPair> topPairs(const DynArray<SimilarPair>& candidates, int k);

bool parseSimilarArgs(const DynArray<std::string>& words, int& k, int& percent);

class SimilarityChecker
{
    private:
    DynArray<SimilarityDoc*> docs;

    void sortByFileId();

    public:
    SimilarityChecker();
    ~SimilarityChecker();
    SimilarityChecker(const SimilarityChecker&)=delete;
    SimilarityChecker& operator=(const SimilarityChecker&)=delete;

    void addDocument(int fileId, const std::string& name, const DynArray<std::string>& lines);

    int documentCount() const;

    SimilarPair comparePair(int a, int b, int visit) const;

    void report(int k, int percent, CommonAncestorFn lca, void* context);
};
