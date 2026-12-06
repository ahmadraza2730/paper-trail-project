#pragma once

#include <iostream>
#include <string>
#include "foundation/DynArray.h"
#include "filters/BloomFilter.h"
#include "search/BPlusTree.h"

void indexInsertLine(BPlusTree& index,int file,int line,const std::string& text);
void indexDeleteLine(BPlusTree& index,int file,int line,const std::string& oldText);
void indexEditLine(BPlusTree& index,int file,int line,const std::string& oldText,
        const std::string& newText);

bool parseSearchTerm(const std::string& raw,std::string& term,bool& isPrefix);

void mergeInto(DynArray<SearchPosting>& result,const DynArray<SearchPosting>& list);
std::string plural(int count,const std::string& word,const std::string& words);

template <class Docs>
void printMatches(const DynArray<SearchPosting>& postings,const DynArray<int>& allowed,
        const Docs& docs,const std::string& bloomNote)
{
    int matches=0;
    int documents=0;
    int lastFile=-1;
    int a=0;
    for (int i=0; i<postings.size(); i++)
    {
        const SearchPosting& p=postings.get(i);
        while (a<allowed.size()&&allowed.get(a)<p.file)
        {
            a++;
        }
        if (a==allowed.size()||allowed.get(a)!=p.file)
        {
            continue;
        }
        int number=0;
        std::string author;
        std::string text;
        if (!docs.workingLine(p.file,p.line,number,author,text))
        {
            continue;
        }
        std::cout<<docs.name(p.file)<<":"<<number<<" ["<<author<<"] "<<text<<std::endl;
        matches++;
        if (p.file!=lastFile)
        {
            documents++;
            lastFile=p.file;
        }
    }
    if (matches==0)
    {
        std::cout<<"no matches"<<std::endl;
        return;
    }
    std::cout<<matches<<plural(matches, " match", " matches")<<" in "<<documents
         << plural(documents, " document", " documents")<<" (bloom: "<<bloomNote<<")"<<std::endl;
}

template <class Docs>
void searchWord(const std::string& word,const BPlusTree& index,const Docs& docs)
{
    DynArray<int> passed;
    int live=docs.liveCount();
    for (int i=0; i<live; i++)
    {
        int file=docs.liveFileId(i);
        const BloomFilter* filter=docs.headFilter(file);
        if (filter==nullptr||filter->mightContain(word))
        {
            passed.add(file);
        }
    }
    if (passed.isEmpty())
    {
        std::cout<<"no matches"<<std::endl;
        return;
    }
    const DynArray<SearchPosting>* found=index.find(word);
    if (found==nullptr)
    {
        std::cout<<"no matches"<<std::endl;
        return;
    }
    std::string note=std::to_string(passed.size())+" of "+std::to_string(live) +
            plural(live, " document", " documents")+" passed";
    printMatches(*found,passed,docs,note);
}

template <class Docs>
void searchPrefix(const std::string& prefix,const BPlusTree& index,const Docs& docs)
{
    DynArray<int> live;
    for (int i=0; i<docs.liveCount(); i++)
    {
        live.add(docs.liveFileId(i));
    }
    DynArray<SearchPosting> postings;
    DynArray<const DynArray<SearchPosting>*> lists;
    index.scanPrefix(prefix,lists);
    for (int i=0; i<lists.size(); i++)
    {
        mergeInto(postings,*lists.get(i));
    }
    printMatches(postings,live,docs, "skipped for prefix queries");
}

template <class Docs>
void runSearch(const std::string& raw,const BPlusTree& index,const Docs& docs)
{
    std::string term;
    bool isPrefix=false;
    if (!parseSearchTerm(raw,term,isPrefix))
    {
        std::cout<<"error: search takes one word or a prefix ending in *"<<std::endl;
        return;
    }
    if (isPrefix)
    {
        searchPrefix(term,index,docs);
    }
    else
    {
        searchWord(term,index,docs);
    }
}
