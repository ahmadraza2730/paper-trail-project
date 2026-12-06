#include "history/Queries.h"
#include "document/DocText.h"
#include "foundation/Stack.h"
#include <iostream>

using namespace std;

AncestorStamps::AncestorStamps()
{
    counter=0;
}

int AncestorStamps::stampAncestors(Commit* start,int idLimit,DynArray<Commit*>& reached,
        int alsoSeen,DynArray<Commit*>& common)
{
    while (stamp.size()<idLimit)
    {
        stamp.add(0);
    }
    counter++;
    int mine=counter;

    Stack<Commit*> pending;
    stamp.set(start->id,mine);
    pending.push(start);
    while (!pending.isEmpty())
    {
        Commit* current=pending.pop();
        reached.add(current);
        for (int i=0; i<current->parentCount; i++)
        {
            Commit* parent=current->parents[i];
            int old=stamp.get(parent->id);
            if (old==mine)
            {
                continue;
            }
            stamp.set(parent->id,mine);
            if (alsoSeen!=0&&old==alsoSeen)
            {
                common.add(parent);
            }
            pending.push(parent);
        }
    }
    return mine;
}

int AncestorStamps::newTraversal()
{
    counter++;
    return counter;
}

void AncestorStamps::mark(const Commit* commit,int traversal)
{
    while (stamp.size()<=commit->id)
    {
        stamp.add(0);
    }
    stamp.set(commit->id,traversal);
}

bool AncestorStamps::reachedBy(const Commit* commit,int traversal) const
{
    if (commit->id>=stamp.size())
    {
        return false;
    }
    return stamp.get(commit->id)==traversal;
}

static void sortNewerFirst(DynArray<Commit*>& commits)
{
    for (int i=1; i<commits.size(); i++)
    {
        Commit* current=commits.get(i);
        int j=i-1;
        while (j>=0&&current->id>commits.get(j)->id)
        {
            commits.set(j+1,commits.get(j));
            j--;
        }
        commits.set(j+1,current);
    }
}

void lowestCommonAncestor(AncestorStamps& stamps,const CommitDag& dag,Commit* a,Commit* b,
        CommonAncestorResult& result)
{
    result.lca=nullptr;
    result.aheadA.clear();
    result.aheadB.clear();

    DynArray<Commit*> fromA;
    DynArray<Commit*> unused;
    int stampA=stamps.stampAncestors(a,dag.idLimit(),fromA,0,unused);

    DynArray<Commit*> fromB;
    DynArray<Commit*> common;
    bool bWasStampedByA=stamps.reachedBy(b,stampA);
    int stampB=stamps.stampAncestors(b,dag.idLimit(),fromB,stampA,common);
    if (bWasStampedByA)
    {
        common.add(b);
    }

    for (int i=0; i<common.size(); i++)
    {
        Commit* c=common.get(i);
        if (result.lca==nullptr||c->depth>result.lca->depth ||
                (c->depth==result.lca->depth&&c->id<result.lca->id))
        {
            result.lca=c;
        }
    }

    for (int i=0; i<fromA.size(); i++)
    {
        if (stamps.reachedBy(fromA.get(i),stampA))
        {
            result.aheadA.add(fromA.get(i));
        }
    }
    int commonStamp=stamps.newTraversal();
    for (int i=0; i<common.size(); i++)
    {
        stamps.mark(common.get(i),commonStamp);
    }
    for (int i=0; i<fromB.size(); i++)
    {
        if (!stamps.reachedBy(fromB.get(i),commonStamp))
        {
            result.aheadB.add(fromB.get(i));
        }
    }
    (void)stampB;
    sortNewerFirst(result.aheadA);
    sortNewerFirst(result.aheadB);
}

static string commitAuthors(const Commit* commit)
{
    DynArray<string> names;
    for (int i=0; i<commit->ops.size(); i++)
    {
        const Op& op=commit->ops.get(i);
        if (op.type==OP_DELETE)
        {
            continue;
        }
        bool seen=false;
        for (int j=0; j<names.size(); j++)
        {
            if (names.get(j)==op.author)
            {
                seen=true;
                break;
            }
        }
        if (!seen)
        {
            names.add(op.author);
        }
    }
    string out="";
    for (int i=0; i<names.size(); i++)
    {
        if (i>0)
        {
            out+=", ";
        }
        out+=names.get(i);
    }
    return out;
}

void printLog(Commit* head)
{
    Commit* current=head;
    while (current!=nullptr)
    {
        cout<<current->name()<<" t="<<current->tick<<" depth "<<current->depth;
        if (current->parentCount==0)
        {
            cout<<" root";
        }
        else
        {
            cout<<" ops "<<current->ops.size();
            if (current->parentCount==2)
            {
                cout<<" merges "<<current->parents[1]->name();
            }
            string authors=commitAuthors(current);
            if (authors!="")
            {
                cout<<" authors "<<authors;
            }
        }
        cout<<endl;
        current=current->parents[0];
    }
}

bool printView(Commit* head,const string& commitName,const string& docName)
{
    Commit* target=head;
    while (target!=nullptr&&target->name()!=commitName)
    {
        target=target->parents[0];
    }
    if (target==nullptr)
    {
        cout<<"error: "<<commitName<<" is not in the first-parent history of "<<docName
             << endl;
        return false;
    }

    Stack<Commit*> chain;
    Commit* current=target;
    while (current!=nullptr)
    {
        chain.push(current);
        current=current->parents[0];
    }

    DocText text;
    while (!chain.isEmpty())
    {
        Commit* commit=chain.pop();
        for (int i=0; i<commit->ops.size(); i++)
        {
            text.apply(commit->ops.get(i));
        }
    }

    int lines=text.lineCount();
    cout<<"view "<<target->name()<<" (read-only, "<<lines
         << (lines==1?" line)":" lines)")<<endl;
    for (int n=1; n<=lines; n++)
    {
        AvlNode* node=text.at(n);
        cout<<n<<" ["<<node->author<<"] "<<node->text<<endl;
    }
    return true;
}

static void printAhead(const string& name,const DynArray<Commit*>& ahead)
{
    cout<<name<<" is "<<ahead.size()<<(ahead.size()==1?" commit":" commits")
         << " ahead";
    if (!ahead.isEmpty())
    {
        cout<<" (";
        for (int i=0; i<ahead.size(); i++)
        {
            if (i>0)
            {
                cout<<", ";
            }
            cout<<ahead.get(i)->name();
        }
        cout<<")";
    }
    cout<<endl;
}

bool printCommon(AncestorStamps& stamps,const CommitDag& dag,Commit* headA,const string& nameA,
        Commit* headB,const string& nameB)
{
    CommonAncestorResult result;
    lowestCommonAncestor(stamps,dag,headA,headB,result);
    if (result.lca==nullptr)
    {
        cout<<"error: "<<nameA<<" and "<<nameB<<" share no common ancestor"<<endl;
        return false;
    }
    cout<<"common ancestor: "<<result.lca->name()<<" (depth "<<result.lca->depth<<")"
         << endl;
    printAhead(nameA,result.aheadA);
    printAhead(nameB,result.aheadB);
    return true;
}
