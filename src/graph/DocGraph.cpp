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
        size_t slash=name.find('/', start);
        int end=slash==string::npos?(int)name.length():(int)slash;
        if (!validName(name.substr(start, end-start)))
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
    return path.substr(0, slash);
}

string displayPath(const string& path, const string& here)
{
    if (folderOf(path)==here)
    {
        return path.substr(path.rfind('/')+1);
    }
    return path;
}

static string absoluteTarget(const string& name, const string& folder)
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

static DynArray<string> findMarkup(const string& text, const string& open, const string& close,
        const string& folder)
{
    DynArray<string> targets;
    int n=(int)text.length();
    int i=0;
    while (i<n)
    {
        if (text.compare(i, open.length(), open)==0)
        {
            int inside=i+(int)open.length();
            size_t end=text.find(close, inside);
            if (end==string::npos)
            {
                break;
            }
            string name=text.substr(inside, (int)end-inside);
            if (validTarget(name))
            {
                targets.add(absoluteTarget(name, folder));
                i=(int)end+(int)close.length();
                continue;
            }
        }
        i++;
    }
    return targets;
}

DynArray<string> linkTargets(const string& text, const string& folder)
{
    return findMarkup(text, "[[", "]]", folder);
}

DynArray<string> embedTargets(const string& text, const string& folder)
{
    return findMarkup(text, "{{embed:", "}}", folder);
}

template <typename T>
static void removeAt(DynArray<T>& list, int i)
{
    for (int j=i; j+1<list.size(); j++)
    {
        list.set(j, list.get(j+1));
    }
    list.remove();
}

static int findEdge(const DynArray<GraphEdge>& list, int other)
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

static int findTarget(const DynArray<UnresolvedTarget>& list, const string& path)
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

static void bumpEdge(DynArray<GraphEdge>& list, int other, int count)
{
    int i=findEdge(list, other);
    if (i==-1)
    {
        GraphEdge edge={other, count};
        list.add(edge);
    }
    else
    {
        list.get(i).count+=count;
    }
}

static void dropEdge(DynArray<GraphEdge>& list, int other, int count)
{
    int i=findEdge(list, other);
    if (i==-1)
    {
        return;
    }
    list.get(i).count-=count;
    if (list.get(i).count<=0)
    {
        removeAt(list, i);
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
        vertices.set(file, new Vertex());
    }
}

void DocGraph::removeVertex(int file, DynArray<GraphEdge>& sources)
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
            dropEdge(vertex(to)->in, file, v->out.get(i).count);
        }
    }
    for (int i=0; i<v->in.size(); i++)
    {
        GraphEdge edge=v->in.get(i);
        if (edge.other!=file)
        {
            dropEdge(vertex(edge.other)->out, file, edge.count);
            sources.add(edge);
        }
    }
    delete v;
    vertices.set(file, nullptr);
}

void DocGraph::clear()
{
    for (int i=0; i<vertices.size(); i++)
    {
        delete vertices.get(i);
    }
    vertices.clear();
}

void DocGraph::addEdge(int from, int to, int count)
{
    bumpEdge(vertex(from)->out, to, count);
    bumpEdge(vertex(to)->in, from, count);
}

void DocGraph::removeEdge(int from, int to, int count)
{
    dropEdge(vertex(from)->out, to, count);
    dropEdge(vertex(to)->in, from, count);
}

void DocGraph::addUnresolved(int from, const string& path, int count)
{
    DynArray<UnresolvedTarget>& list=vertex(from)->unresolved;
    int i=findTarget(list, path);
    if (i==-1)
    {
        UnresolvedTarget target={path, count};
        list.add(target);
    }
    else
    {
        list.get(i).count+=count;
    }
}

void DocGraph::removeUnresolved(int from, const string& path, int count)
{
    DynArray<UnresolvedTarget>& list=vertex(from)->unresolved;
    int i=findTarget(list, path);
    if (i==-1)
    {
        return;
    }
    list.get(i).count-=count;
    if (list.get(i).count<=0)
    {
        removeAt(list, i);
    }
}

int DocGraph::takeUnresolved(int from, const string& path)
{
    DynArray<UnresolvedTarget>& list=vertex(from)->unresolved;
    int i=findTarget(list, path);
    if (i==-1)
    {
        return 0;
    }
    int count=list.get(i).count;
    removeAt(list, i);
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

int DocGraph::edgeCount(int from, int to) const
{
    const DynArray<GraphEdge>& list=outgoing(from);
    int i=findEdge(list, to);
    return i==-1?0:list.get(i).count;
}

struct DfsStep
{
    int node;
    int from;
};

bool DocGraph::reaches(int start, int goal, DynArray<int>& path) const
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
    DfsStep first={start, -1};
    stack.push(first);
    while (!stack.isEmpty())
    {
        DfsStep step=stack.pop();
        if (visited.get(step.node))
        {
            continue;
        }
        visited.set(step.node, true);
        parent.set(step.node, step.from);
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
                DfsStep next={out.get(i).other, step.node};
                stack.push(next);
            }
        }
    }
    return false;
}

void LinkGraphs::countTargets(DocGraph& graph, int file, const DynArray<string>& targets, int sign,
        const GraphDocuments& docs)
{
    for (int i=0; i<targets.size(); i++)
    {
        const string& path=targets.get(i);
        int to=docs.findLive(path);
        if (to!=-1&&graph.hasVertex(to))
        {
            if (sign>0)
            {
                graph.addEdge(file, to, 1);
            }
            else
            {
                graph.removeEdge(file, to, 1);
            }
        }
        else
        {
            if (sign>0)
            {
                graph.addUnresolved(file, path, 1);
            }
            else
            {
                graph.removeUnresolved(file, path, 1);
            }
        }
    }
}

static void diffTargets(const DynArray<string>& oldTargets, const DynArray<string>& newTargets,
        DynArray<string>& gone, DynArray<string>& added)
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
                used.set(j, true);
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

void LinkGraphs::healAll(const GraphDocuments& docs)
{
    DocGraph* graphs[2]={&links, &embeds};
    for (int g=0; g<2; g++)
    {
        DocGraph& graph=*graphs[g];
        for (int d=0; d<docs.liveCount(); d++)
        {
            int from=docs.liveFileId(d);
            if (!graph.hasVertex(from))
            {
                continue;
            }
            DynArray<UnresolvedTarget> waiting=graph.unresolved(from);
            for (int i=0; i<waiting.size(); i++)
            {
                int to=docs.findLive(waiting.get(i).path);
                if (to!=-1&&graph.hasVertex(to))
                {
                    int count=graph.takeUnresolved(from, waiting.get(i).path);
                    graph.addEdge(from, to, count);
                }
            }
        }
    }
}

void LinkGraphs::addDocument(int file, const GraphDocuments& docs)
{
    links.addVertex(file);
    embeds.addVertex(file);
    string folder=folderOf(docs.path(file));
    for (int i=0; i<docs.savedLineCount(file); i++)
    {
        string text=docs.savedLine(file, i);
        countTargets(links, file, linkTargets(text, folder), 1, docs);
        countTargets(embeds, file, embedTargets(text, folder), 1, docs);
    }
    healAll(docs);
}

void LinkGraphs::removeDocument(int file, const GraphDocuments& docs)
{
    string path=docs.path(file);
    DocGraph* graphs[2]={&links, &embeds};
    for (int g=0; g<2; g++)
    {
        DynArray<GraphEdge> sources;
        graphs[g]->removeVertex(file, sources);
        for (int i=0; i<sources.size(); i++)
        {
            graphs[g]->addUnresolved(sources.get(i).other, path, sources.get(i).count);
        }
    }
}

bool LinkGraphs::embedCycle(int file, const DynArray<SavedChange>& changes,
        const GraphDocuments& docs, DynArray<int>& cycle) const
{
    string folder=folderOf(docs.path(file));
    for (int c=0; c<changes.size(); c++)
    {
        DynArray<string> targets=embedTargets(changes.get(c).newText, folder);
        for (int i=0; i<targets.size(); i++)
        {
            int to=docs.findLive(targets.get(i));
            if (to==-1||!embeds.hasVertex(to))
            {
                continue;
            }
            if (to==file)
            {
                cycle.clear();
                cycle.add(file);
                cycle.add(file);
                return true;
            }
            if (embeds.reaches(to, file, cycle))
            {
                cycle.add(to);
                return true;
            }
        }
    }
    return false;
}

void LinkGraphs::printCycle(const DynArray<int>& cycle, const string& here,
        const GraphDocuments& docs) const
{
    cout<<"  ";
    for (int i=0; i<cycle.size(); i++)
    {
        if (i>0)
        {
            cout<<" -> ";
        }
        cout<<displayPath(docs.path(cycle.get(i)), here);
    }
    cout<<endl;
}

bool LinkGraphs::applySavedOps(int file, const DynArray<SavedChange>& changes, const string& action,
        const GraphDocuments& docs)
{
    DynArray<int> cycle;
    if (embedCycle(file, changes, docs, cycle))
    {
        cout<<"error: "<<action<<" rejected, it would create an embed cycle"<<endl;
        printCycle(cycle, folderOf(docs.path(file)), docs);
        return false;
    }
    string folder=folderOf(docs.path(file));
    for (int c=0; c<changes.size(); c++)
    {
        const SavedChange& change=changes.get(c);
        DynArray<string> gone;
        DynArray<string> added;
        diffTargets(linkTargets(change.oldText, folder), linkTargets(change.newText, folder), gone,
                added);
        countTargets(links, file, gone, -1, docs);
        countTargets(links, file, added, 1, docs);

        DynArray<string> goneEmbeds;
        DynArray<string> addedEmbeds;
        diffTargets(embedTargets(change.oldText, folder), embedTargets(change.newText, folder),
                goneEmbeds, addedEmbeds);
        countTargets(embeds, file, goneEmbeds, -1, docs);
        countTargets(embeds, file, addedEmbeds, 1, docs);
    }
    return true;
}

bool LinkGraphs::checkEmbed(int file, const string& name, const GraphDocuments& docs) const
{
    if (!validTarget(name))
    {
        cout<<"error: invalid name \""<<name<<"\""<<endl;
        return false;
    }
    string folder=folderOf(docs.path(file));
    int to=docs.findLive(absoluteTarget(name, folder));
    if (to==-1||!embeds.hasVertex(to))
    {
        return true;
    }
    DynArray<int> cycle;
    bool rejected=false;
    if (to==file)
    {
        cycle.add(file);
        cycle.add(file);
        rejected=true;
    }
    else if (embeds.reaches(to, file, cycle))
    {
        cycle.add(to);
        rejected=true;
    }
    if (rejected)
    {
        cout<<"error: embed rejected, it would create a cycle"<<endl;
        printCycle(cycle, folder, docs);
        return false;
    }
    return true;
}

int LinkGraphs::linksOut(int file) const
{
    return links.outgoing(file).size();
}

int LinkGraphs::backlinkCount(int file) const
{
    return links.incoming(file).size();
}

void LinkGraphs::runBacklinks(int file, const string& here, const GraphDocuments& docs) const
{
    const DynArray<GraphEdge>& in=links.incoming(file);
    for (int i=0; i<in.size(); i++)
    {
        cout<<displayPath(docs.path(in.get(i).other), here)<<endl;
    }
}

static bool parseHops(const string& raw, int& hops)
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

void LinkGraphs::runRelated(int file, const string& rawHops, const string& here,
        const GraphDocuments& docs) const
{
    int hops=0;
    if (!parseHops(rawHops, hops))
    {
        cout<<"error: usage: related <h>"<<endl;
        return;
    }
    if (!links.hasVertex(file))
    {
        return;
    }
    DynArray<int> distance;
    for (int i=0; i<links.idLimit(); i++)
    {
        distance.add(-1);
    }
    RingQueue<int> queue;
    distance.set(file, 0);
    queue.add(file);
    while (!queue.isEmpty())
    {
        int at=queue.remove();
        if (distance.get(at)==hops)
        {
            continue;
        }
        const DynArray<GraphEdge>& out=links.outgoing(at);
        for (int i=0; i<out.size(); i++)
        {
            int next=out.get(i).other;
            if (distance.get(next)==-1)
            {
                distance.set(next, distance.get(at)+1);
                cout<<distance.get(next)<<" "<<displayPath(docs.path(next), here)<<endl;
                queue.add(next);
            }
        }
    }
}

void LinkGraphs::runBroken(const string& here, const GraphDocuments& docs) const
{
    for (int d=0; d<docs.liveCount(); d++)
    {
        int file=docs.liveFileId(d);
        string source=displayPath(docs.path(file), here);
        const DynArray<UnresolvedTarget>& waitingLinks=links.unresolved(file);
        for (int i=0; i<waitingLinks.size(); i++)
        {
            cout<<source<<" -> "<<displayPath(waitingLinks.get(i).path, here)<<" (link)"
                 << endl;
        }
        const DynArray<UnresolvedTarget>& waitingEmbeds=embeds.unresolved(file);
        for (int i=0; i<waitingEmbeds.size(); i++)
        {
            cout<<source<<" -> "<<displayPath(waitingEmbeds.get(i).path, here)<<" (embed)"
                 << endl;
        }
    }
}

void LinkGraphs::runOrphans(const string& here, const GraphDocuments& docs) const
{
    for (int d=0; d<docs.liveCount(); d++)
    {
        int file=docs.liveFileId(d);
        if (links.incoming(file).isEmpty())
        {
            cout<<displayPath(docs.path(file), here)<<endl;
        }
    }
}

static bool isExpanding(const DynArray<int>& expanding, int file)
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

static const int MAX_EMBED_LEVELS=8;

static void expandLine(const string& text, const string& folder, int level,
        DynArray<int>& expanding, const GraphDocuments& docs)
{
    DynArray<string> targets=embedTargets(text, folder);
    string indent(4*level, ' ');
    for (int t=0; t<targets.size(); t++)
    {
        int file=docs.findLive(targets.get(t));
        if (file==-1)
        {
            continue;
        }
        if (isExpanding(expanding, file))
        {
            cout<<indent<<"[embed cycle skipped]"<<endl;
            continue;
        }
        expanding.add(file);
        string inner=folderOf(docs.path(file));
        for (int i=0; i<docs.workingLineCount(file); i++)
        {
            string author;
            string line;
            docs.workingLine(file, i, author, line);
            cout<<indent<<"["<<author<<"] "<<line<<endl;
            if (level<MAX_EMBED_LEVELS)
            {
                expandLine(line, inner, level+1, expanding, docs);
            }
        }
        expanding.remove();
    }
}

void LinkGraphs::printEmbeds(int file, const string& lineText, const GraphDocuments& docs) const
{
    DynArray<int> expanding;
    expanding.add(file);
    expandLine(lineText, folderOf(docs.path(file)), 1, expanding, docs);
}

void LinkGraphs::rebuild(const GraphDocuments& docs)
{
    links.clear();
    embeds.clear();
    for (int d=0; d<docs.liveCount(); d++)
    {
        links.addVertex(docs.liveFileId(d));
        embeds.addVertex(docs.liveFileId(d));
    }
    for (int d=0; d<docs.liveCount(); d++)
    {
        int file=docs.liveFileId(d);
        string folder=folderOf(docs.path(file));
        for (int i=0; i<docs.savedLineCount(file); i++)
        {
            string text=docs.savedLine(file, i);
            countTargets(links, file, linkTargets(text, folder), 1, docs);
            countTargets(embeds, file, embedTargets(text, folder), 1, docs);
        }
    }
}

static bool sameEdges(const DynArray<GraphEdge>& a, const DynArray<GraphEdge>& b)
{
    if (a.size()!=b.size())
    {
        return false;
    }
    for (int i=0; i<a.size(); i++)
    {
        int j=findEdge(b, a.get(i).other);
        if (j==-1||b.get(j).count!=a.get(i).count)
        {
            return false;
        }
    }
    return true;
}

static bool sameTargets(const DynArray<UnresolvedTarget>& a, const DynArray<UnresolvedTarget>& b)
{
    if (a.size()!=b.size())
    {
        return false;
    }
    for (int i=0; i<a.size(); i++)
    {
        int j=findTarget(b, a.get(i).path);
        if (j==-1||b.get(j).count!=a.get(i).count)
        {
            return false;
        }
    }
    return true;
}

static bool sameGraph(const DocGraph& a, const DocGraph& b, const string& kind,
        const GraphDocuments& docs, string& why)
{
    int limit=a.idLimit()>b.idLimit()?a.idLimit():b.idLimit();
    for (int file=0; file<limit; file++)
    {
        if (a.hasVertex(file)!=b.hasVertex(file))
        {
            why=kind+" graph: vertex F"+to_string(file)+" differs";
            return false;
        }
        if (!a.hasVertex(file))
        {
            continue;
        }
        string name=docs.path(file);
        if (!sameEdges(a.outgoing(file), b.outgoing(file)))
        {
            why=kind+" graph: outgoing edges of "+name+" differ";
            return false;
        }
        if (!sameEdges(a.incoming(file), b.incoming(file)))
        {
            why=kind+" graph: incoming edges of "+name+" differ";
            return false;
        }
        if (!sameTargets(a.unresolved(file), b.unresolved(file)))
        {
            why=kind+" graph: unresolved list of "+name+" differs";
            return false;
        }
    }
    return true;
}

bool LinkGraphs::sameAs(const LinkGraphs& other, const GraphDocuments& docs, string& why) const
{
    return sameGraph(links, other.links, "link", docs, why) &&
            sameGraph(embeds, other.embeds, "embed", docs, why);
}

bool LinkGraphs::embedHasCycle(const GraphDocuments& docs) const
{
    DynArray<int> path;
    for (int d=0; d<docs.liveCount(); d++)
    {
        int from=docs.liveFileId(d);
        const DynArray<GraphEdge>& out=embeds.outgoing(from);
        for (int i=0; i<out.size(); i++)
        {
            if (out.get(i).other==from||embeds.reaches(out.get(i).other, from, path))
            {
                return true;
            }
        }
    }
    return false;
}
