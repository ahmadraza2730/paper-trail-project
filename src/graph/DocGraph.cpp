#include "graph/DocGraph.h"
#include "foundation/RingQueue.h"
#include "foundation/Stack.h"
#include <iostream>

using namespace std;

static bool validName(const string& name)
{
    if (name.length()<1||name.length()>32||name=="..")
    {
        return false;
    }
    for (int i=0; i<(int)name.length(); i++)
    {
        char c=name[i];
        bool letter=(c>='a'&&c<='z')||(c>='A'&&c<='Z');
        bool digit=c>='0'&&c<='9';
        if (!letter&&!digit&&c!='.'&&c!='_'&&c!='-')
        {
            return false;
        }
    }
    return true;
}

bool validTarget(const string& name)
{
    if (name.empty()||name[0]!='/')
    {
        return validName(name);
    }
    int start=1;
    while (true)
    {
        size_t slash=name.find('/',start);
        int end=slash==string::npos?(int)name.length():(int)slash;
        if (!validName(name.substr(start,end-start)))
        {
            return false;
        }
        if (slash==string::npos)
        {
            return true;
        }
        start=end+1;
    }
}

string folderOf(const string& path)
{
    size_t slash=path.rfind('/');
    if (slash==string::npos||slash==0)
    {
        return "/";
    }
    return path.substr(0,slash);
}

string displayPath(const string& path,const string& here)
{
    if (folderOf(path)==here)
    {
        return path.substr(path.rfind('/')+1);
    }
    return path;
}

string absoluteTarget(const string& name,const string& folder)
{
    if (name[0]=='/')
    {
        return name;
    }
    if (folder=="/")
    {
        return "/"+name;
    }
    return folder+"/"+name;
}

static DynArray<string> findMarkup(const string& text,const string& open,const string& close,
        const string& folder)
{
    DynArray<string> targets;
    int n=(int)text.length();
    int i=0;
    while (i<n)
    {
        if (text.compare(i,open.length(),open)==0)
        {
            int inside=i+(int)open.length();
            size_t end=text.find(close,inside);
            if (end==string::npos)
            {
                break;
            }
            string name=text.substr(inside,(int)end-inside);
            if (validTarget(name))
            {
                targets.add(absoluteTarget(name,folder));
                i=(int)end+(int)close.length();
                continue;
            }
        }
        i++;
    }
    return targets;
}

DynArray<string> linkTargets(const string& text,const string& folder)
{
    return findMarkup(text, "[[", "]]",folder);
}

DynArray<string> embedTargets(const string& text,const string& folder)
{
    return findMarkup(text, "{{embed:", "}}",folder);
}

template <typename T>
static void removeAt(DynArray<T>& list,int i)
{
    for (int j=i; j+1<list.size(); j++)
    {
        list.set(j,list.get(j+1));
    }
    list.remove();
}

static int findEdge(const DynArray<GraphEdge>& list,int other)
{
    for (int i=0; i<list.size(); i++)
    {
        if (list.get(i).other==other)
        {
            return i;
        }
    }
    return -1;
}

static int findTarget(const DynArray<UnresolvedTarget>& list,const string& path)
{
    for (int i=0; i<list.size(); i++)
    {
        if (list.get(i).path==path)
        {
            return i;
        }
    }
    return -1;
}

static void bumpEdge(DynArray<GraphEdge>& list,int other,int count)
{
    int i=findEdge(list,other);
    if (i==-1)
    {
        GraphEdge edge={other,count};
        list.add(edge);
    }
    else
    {
        list.get(i).count+=count;
    }
}

static void dropEdge(DynArray<GraphEdge>& list,int other,int count)
{
    int i=findEdge(list,other);
    if (i==-1)
    {
        return;
    }
    list.get(i).count-=count;
    if (list.get(i).count<=0)
    {
        removeAt(list,i);
    }
}

DocGraph::DocGraph()
{
}

DocGraph::~DocGraph()
{
    clear();
}

DocGraph::Vertex* DocGraph::vertex(int file) const
{
    if (file<0||file>=vertices.size())
    {
        return nullptr;
    }
    return vertices.get(file);
}

bool DocGraph::hasVertex(int file) const
{
    return vertex(file)!=nullptr;
}

int DocGraph::idLimit() const
{
    return vertices.size();
}

void DocGraph::addVertex(int file)
{
    while (vertices.size()<=file)
    {
        vertices.add(nullptr);
    }
    if (vertices.get(file)==nullptr)
    {
        vertices.set(file,new Vertex());
    }
}

void DocGraph::removeVertex(int file,DynArray<GraphEdge>& sources)
{
    Vertex* v=vertex(file);
    if (v==nullptr)
    {
        return;
    }
    for (int i=0; i<v->out.size(); i++)
    {
        int to=v->out.get(i).other;
        if (to!=file)
        {
            dropEdge(vertex(to)->in,file,v->out.get(i).count);
        }
    }
    for (int i=0; i<v->in.size(); i++)
    {
        GraphEdge edge=v->in.get(i);
        if (edge.other!=file)
        {
            dropEdge(vertex(edge.other)->out,file,edge.count);
            sources.add(edge);
        }
    }
    delete v;
    vertices.set(file,nullptr);
}

void DocGraph::clear()
{
    for (int i=0; i<vertices.size(); i++)
    {
        delete vertices.get(i);
    }
    vertices.clear();
}

void DocGraph::addEdge(int from,int to,int count)
{
    bumpEdge(vertex(from)->out,to,count);
    bumpEdge(vertex(to)->in,from,count);
}

void DocGraph::removeEdge(int from,int to,int count)
{
    dropEdge(vertex(from)->out,to,count);
    dropEdge(vertex(to)->in,from,count);
}

void DocGraph::addUnresolved(int from,const string& path,int count)
{
    DynArray<UnresolvedTarget>& list=vertex(from)->unresolved;
    int i=findTarget(list,path);
    if (i==-1)
    {
        UnresolvedTarget target={path,count};
        list.add(target);
    }
    else
    {
        list.get(i).count+=count;
    }
}

void DocGraph::removeUnresolved(int from,const string& path,int count)
{
    DynArray<UnresolvedTarget>& list=vertex(from)->unresolved;
    int i=findTarget(list,path);
    if (i==-1)
    {
        return;
    }
    list.get(i).count-=count;
    if (list.get(i).count<=0)
    {
        removeAt(list,i);
    }
}

int DocGraph::takeUnresolved(int from,const string& path)
{
    DynArray<UnresolvedTarget>& list=vertex(from)->unresolved;
    int i=findTarget(list,path);
    if (i==-1)
    {
        return 0;
    }
    int count=list.get(i).count;
    removeAt(list,i);
    return count;
}

const DynArray<GraphEdge>& DocGraph::outgoing(int file) const
{
    Vertex* v=vertex(file);
    return v==nullptr?noEdges:v->out;
}

const DynArray<GraphEdge>& DocGraph::incoming(int file) const
{
    Vertex* v=vertex(file);
    return v==nullptr?noEdges:v->in;
}

const DynArray<UnresolvedTarget>& DocGraph::unresolved(int file) const
{
    Vertex* v=vertex(file);
    return v==nullptr?noTargets:v->unresolved;
}

int DocGraph::edgeCount(int from,int to) const
{
    const DynArray<GraphEdge>& list=outgoing(from);
    int i=findEdge(list,to);
    return i==-1?0:list.get(i).count;
}

struct DfsStep
{
    int node;
    int from;
};

bool DocGraph::reaches(int start,int goal,DynArray<int>& path) const
{
    path.clear();
    if (!hasVertex(start))
    {
        return false;
    }
    DynArray<bool> visited;
    DynArray<int> parent;
    for (int i=0; i<vertices.size(); i++)
    {
        visited.add(false);
        parent.add(-1);
    }
    Stack<DfsStep> stack;
    DfsStep first={start,-1};
    stack.push(first);
    while (!stack.isEmpty())
    {
        DfsStep step=stack.pop();
        if (visited.get(step.node))
        {
            continue;
        }
        visited.set(step.node,true);
        parent.set(step.node,step.from);
        if (step.node==goal)
        {
            DynArray<int> back;
            for (int at=goal; at!=-1; at=parent.get(at))
            {
                back.add(at);
            }
            for (int i=back.size()-1; i>=0; i--)
            {
                path.add(back.get(i));
            }
            return true;
        }
        const DynArray<GraphEdge>& out=outgoing(step.node);
        for (int i=out.size()-1; i>=0; i--)
        {
            if (!visited.get(out.get(i).other))
            {
                DfsStep next={out.get(i).other,step.node};
                stack.push(next);
            }
        }
    }
    return false;
}


void diffTargets(const DynArray<string>& oldTargets,const DynArray<string>& newTargets,
        DynArray<string>& gone,DynArray<string>& added)
{
    DynArray<bool> used;
    for (int j=0; j<newTargets.size(); j++)
    {
        used.add(false);
    }
    for (int i=0; i<oldTargets.size(); i++)
    {
        bool matched=false;
        for (int j=0; j<newTargets.size()&&!matched; j++)
        {
            if (!used.get(j)&&newTargets.get(j)==oldTargets.get(i))
            {
                used.set(j,true);
                matched=true;
            }
        }
        if (!matched)
        {
            gone.add(oldTargets.get(i));
        }
    }
    for (int j=0; j<newTargets.size(); j++)
    {
        if (!used.get(j))
        {
            added.add(newTargets.get(j));
        }
    }
}

int LinkGraphs::linksOut(int file) const
{
    return links.outgoing(file).size();
}

int LinkGraphs::backlinkCount(int file) const
{
    return links.incoming(file).size();
}

bool parseHops(const string& raw,int& hops)
{
    if (raw.empty()||raw.length()>9)
    {
        return false;
    }
    hops=0;
    for (int i=0; i<(int)raw.length(); i++)
    {
        if (raw[i]<'0'||raw[i]>'9')
        {
            return false;
        }
        hops=hops*10+(raw[i]-'0');
    }
    return true;
}

bool isExpanding(const DynArray<int>& expanding,int file)
{
    for (int i=0; i<expanding.size(); i++)
    {
        if (expanding.get(i)==file)
        {
            return true;
        }
    }
    return false;
}

bool sameEdges(const DynArray<GraphEdge>& a,const DynArray<GraphEdge>& b)
{
    if (a.size()!=b.size())
    {
        return false;
    }
    for (int i=0; i<a.size(); i++)
    {
        int j=findEdge(b,a.get(i).other);
        if (j==-1||b.get(j).count!=a.get(i).count)
        {
            return false;
        }
    }
    return true;
}

bool sameTargets(const DynArray<UnresolvedTarget>& a,const DynArray<UnresolvedTarget>& b)
{
    if (a.size()!=b.size())
    {
        return false;
    }
    for (int i=0; i<a.size(); i++)
    {
        int j=findTarget(b,a.get(i).path);
        if (j==-1||b.get(j).count!=a.get(i).count)
        {
            return false;
        }
    }
    return true;
}

