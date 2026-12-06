#include "search/Search.h"
#include "search/BPlusTree.h"
#include "foundation/Tokenizer.h"
#include <iostream>

using namespace std;


static bool hasToken(const DynArray<string>& tokens,const string& token)
{
    for (int i=0; i<tokens.size(); i++)
    {
        if (tokens.get(i)==token)
        {
            return true;
        }
    }
    return false;
}

static DynArray<string> distinctTokens(const string& text)
{
    DynArray<string> all=tokenize(text);
    DynArray<string> distinct;
    for (int i=0; i<all.size(); i++)
    {
        if (!hasToken(distinct,all.get(i)))
        {
            distinct.add(all.get(i));
        }
    }
    return distinct;
}

void indexInsertLine(BPlusTree& index,int file,int line,const string& text)
{
    DynArray<string> tokens=distinctTokens(text);
    for (int i=0; i<tokens.size(); i++)
    {
        index.addPosting(tokens.get(i),file,line);
    }
}

void indexDeleteLine(BPlusTree& index,int file,int line,const string& oldText)
{
    DynArray<string> tokens=distinctTokens(oldText);
    for (int i=0; i<tokens.size(); i++)
    {
        index.removePosting(tokens.get(i),file,line);
    }
}

void indexEditLine(BPlusTree& index,int file,int line,const string& oldText,
        const string& newText)
{
    DynArray<string> oldTokens=distinctTokens(oldText);
    DynArray<string> newTokens=distinctTokens(newText);
    for (int i=0; i<oldTokens.size(); i++)
    {
        if (!hasToken(newTokens,oldTokens.get(i)))
        {
            index.removePosting(oldTokens.get(i),file,line);
        }
    }
    for (int i=0; i<newTokens.size(); i++)
    {
        if (!hasToken(oldTokens,newTokens.get(i)))
        {
            index.addPosting(newTokens.get(i),file,line);
        }
    }
}

static bool isLetterOrDigit(char c)
{
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9');
}

static char toLower(char c)
{
    if (c>='A'&&c<='Z')
    {
        return c-'A'+'a';
    }
    return c;
}

bool parseSearchTerm(const string& raw,string& term,bool& isPrefix)
{
    int n=(int)raw.length();
    isPrefix=n>0&&raw[n-1]=='*';
    int end=isPrefix?n-1:n;
    if (end==0)
    {
        return false;
    }
    string lowered="";
    for (int i=0; i<end; i++)
    {
        if (!isLetterOrDigit(raw[i]))
        {
            return false;
        }
        lowered+=toLower(raw[i]);
    }
    term=lowered;
    return true;
}

static bool comesBefore(const SearchPosting& a,const SearchPosting& b)
{
    if (a.file!=b.file)
    {
        return a.file<b.file;
    }
    return a.line<b.line;
}

static bool samePosting(const SearchPosting& a,const SearchPosting& b)
{
    return a.file==b.file&&a.line==b.line;
}

void mergeInto(DynArray<SearchPosting>& result,const DynArray<SearchPosting>& list)
{
    DynArray<SearchPosting> merged;
    int i=0;
    int j=0;
    while (i<result.size()||j<list.size())
    {
        SearchPosting next={0,0};
        if (j==list.size()||(i<result.size()&&!comesBefore(list.get(j),result.get(i))))
        {
            next=result.get(i);
            i++;
        }
        else
        {
            next=list.get(j);
            j++;
        }
        if (merged.isEmpty()||!samePosting(merged.get(merged.size()-1),next))
        {
            merged.add(next);
        }
    }
    result=merged;
}

string plural(int count,const string& word,const string& words)
{
    return count==1?word:words;
}

