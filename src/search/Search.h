#pragma once

#include <string>
#include "foundation/DynArray.h"
#include "filters/BloomFilter.h"

struct SearchPosting
{
    int file;
    int line;
};

typedef void (*PostingListFn)(const DynArray<SearchPosting>& postings, void* context);

struct WordIndex
{
    void* context;

    void (*addPostingFn)(void* context, const std::string& token, int file, int line);

    void (*removePostingFn)(void* context, const std::string& token, int file, int line);

    const DynArray<SearchPosting>* (*findFn)(void* context, const std::string& token);

    void (*scanPrefixFn)(void* context, const std::string& prefix, PostingListFn fn,
            void* fnContext);

    void addPosting(const std::string& token, int file, int line) const
    {
        addPostingFn(context, token, file, line);
    }
    void removePosting(const std::string& token, int file, int line) const
    {
        removePostingFn(context, token, file, line);
    }
    const DynArray<SearchPosting>* find(const std::string& token) const
    {
        return findFn(context, token);
    }
    void scanPrefix(const std::string& prefix, PostingListFn fn, void* fnContext) const
    {
        scanPrefixFn(context, prefix, fn, fnContext);
    }
};

struct SearchDocuments
{
    void* context;

    int (*liveCountFn)(void* context);
    int (*liveFileIdFn)(void* context, int i);

    const BloomFilter* (*headFilterFn)(void* context, int file);

    std::string (*nameFn)(void* context, int file);

    bool (*workingLineFn)(void* context, int file, int line, int& number, std::string& author,
            std::string& text);

    int liveCount() const
    {
        return liveCountFn(context);
    }
    int liveFileId(int i) const
    {
        return liveFileIdFn(context, i);
    }
    const BloomFilter* headFilter(int file) const
    {
        return headFilterFn(context, file);
    }
    std::string name(int file) const
    {
        return nameFn(context, file);
    }
    bool workingLine(int file, int line, int& number, std::string& author,
            std::string& text) const
    {
        return workingLineFn(context, file, line, number, author, text);
    }
};

void indexInsertLine(WordIndex& index, int file, int line, const std::string& text);
void indexDeleteLine(WordIndex& index, int file, int line, const std::string& oldText);
void indexEditLine(WordIndex& index, int file, int line, const std::string& oldText,
        const std::string& newText);

bool parseSearchTerm(const std::string& raw, std::string& term, bool& isPrefix);

void runSearch(const std::string& raw, const WordIndex& index, const SearchDocuments& docs);
