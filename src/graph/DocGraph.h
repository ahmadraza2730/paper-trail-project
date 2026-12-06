#pragma once

#include <iostream>
#include <string>
#include "foundation/DynArray.h"
#include "foundation/RingQueue.h"
#include "foundation/Stack.h"

DynArray<std::string> linkTargets(const std::string& text,const std::string& folder);
DynArray<std::string> embedTargets(const std::string& text,const std::string& folder);

bool validTarget(const std::string& name);

std::string folderOf(const std::string& path);

std::string displayPath(const std::string& path,const std::string& here);

struct GraphEdge
{
    int other;
    int count;
};

struct UnresolvedTarget
{
    std::string path;
    int count;
};

class DocGraph
{
    private:
    struct Vertex
    {
        DynArray<GraphEdge> out;
        DynArray<GraphEdge> in;
        DynArray<UnresolvedTarget> unresolved;
    };

    DynArray<Vertex*> vertices;
    DynArray<GraphEdge> noEdges;
    DynArray<UnresolvedTarget> noTargets;

    Vertex* vertex(int file) const;

    public:
    DocGraph();
    ~DocGraph();
    DocGraph(const DocGraph&)=delete;
    DocGraph& operator=(const DocGraph&)=delete;

    bool hasVertex(int file) const;
    int idLimit() const;
    void addVertex(int file);
    void removeVertex(int file,DynArray<GraphEdge>& sources);
    void clear();

    void addEdge(int from,int to,int count);
    void removeEdge(int from,int to,int count);
    void addUnresolved(int from,const std::string& path,int count);
    void removeUnresolved(int from,const std::string& path,int count);

    int takeUnresolved(int from,const std::string& path);

    const DynArray<GraphEdge>& outgoing(int file) const;
    const DynArray<GraphEdge>& incoming(int file) const;
    const DynArray<UnresolvedTarget>& unresolved(int file) const;
    int edgeCount(int from,int to) const;

    bool reaches(int start,int goal,DynArray<int>& path) const;
};

struct SavedChange
{
    std::string oldText;
    std::string newText;
};

class LinkGraphs
{
    private:
    DocGraph links;
    DocGraph embeds;

    template <class Docs>
    void countTargets(DocGraph& graph,int file,const DynArray<std::string>& targets,int sign,
            const Docs& docs);
    template <class Docs>
    void healAll(const Docs& docs);
    template <class Docs>
    bool embedCycle(int file,const DynArray<SavedChange>& changes,const Docs& docs,
            DynArray<int>& cycle) const;
    template <class Docs>
    void printCycle(const DynArray<int>& cycle,const std::string& here,
            const Docs& docs) const;

    public:
    LinkGraphs()
    {
    }
    LinkGraphs(const LinkGraphs&)=delete;
    LinkGraphs& operator=(const LinkGraphs&)=delete;

    const DocGraph& linkGraph() const
    {
        return links;
    }
    const DocGraph& embedGraph() const
    {
        return embeds;
    }

    template <class Docs>
    void addDocument(int file,const Docs& docs);

    template <class Docs>
    void removeDocument(int file,const Docs& docs);

    template <class Docs>
    bool applySavedOps(int file,const DynArray<SavedChange>& changes,const std::string& action,
            const Docs& docs);

    template <class Docs>
    bool checkEmbed(int file,const std::string& name,const Docs& docs) const;

    int linksOut(int file) const;
    int backlinkCount(int file) const;

    template <class Docs>
    void runBacklinks(int file,const std::string& here,const Docs& docs) const;
    template <class Docs>
    void runRelated(int file,const std::string& rawHops,const std::string& here,
            const Docs& docs) const;
    template <class Docs>
    void runBroken(const std::string& here,const Docs& docs) const;
    template <class Docs>
    void runOrphans(const std::string& here,const Docs& docs) const;

    template <class Docs>
    void printEmbeds(int file,const std::string& lineText,const Docs& docs) const;

    template <class Docs>
    void rebuild(const Docs& docs);
    template <class Docs>
    bool sameAs(const LinkGraphs& other,const Docs& docs,std::string& why) const;
    template <class Docs>
    bool embedHasCycle(const Docs& docs) const;
};

std::string absoluteTarget(const std::string& name,const std::string& folder);
void diffTargets(const DynArray<std::string>& oldTargets,const DynArray<std::string>& newTargets,
        DynArray<std::string>& gone,DynArray<std::string>& added);
bool parseHops(const std::string& raw,int& hops);
bool isExpanding(const DynArray<int>& expanding,int file);
bool sameEdges(const DynArray<GraphEdge>& a,const DynArray<GraphEdge>& b);
bool sameTargets(const DynArray<UnresolvedTarget>& a,const DynArray<UnresolvedTarget>& b);

template <class Docs>
void LinkGraphs::countTargets(DocGraph& graph,int file,const DynArray<std::string>& targets,int sign,
        const Docs& docs)
{
    for (int i=0; i<targets.size(); i++)
    {
        const std::string& path=targets.get(i);
        int to=docs.findLive(path);
        if (to!=-1&&graph.hasVertex(to))
        {
            if (sign>0)
            {
                graph.addEdge(file,to,1);
            }
            else
            {
                graph.removeEdge(file,to,1);
            }
        }
        else
        {
            if (sign>0)
            {
                graph.addUnresolved(file,path,1);
            }
            else
            {
                graph.removeUnresolved(file,path,1);
            }
        }
    }
}

template <class Docs>
void LinkGraphs::healAll(const Docs& docs)
{
    DocGraph* graphs[2]={&links,&embeds};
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
                    int count=graph.takeUnresolved(from,waiting.get(i).path);
                    graph.addEdge(from,to,count);
                }
            }
        }
    }
}

template <class Docs>
void LinkGraphs::addDocument(int file,const Docs& docs)
{
    links.addVertex(file);
    embeds.addVertex(file);
    std::string folder=folderOf(docs.path(file));
    for (int i=0; i<docs.savedLineCount(file); i++)
    {
        std::string text=docs.savedLine(file,i);
        countTargets(links,file,linkTargets(text,folder),1,docs);
        countTargets(embeds,file,embedTargets(text,folder),1,docs);
    }
    healAll(docs);
}

template <class Docs>
void LinkGraphs::removeDocument(int file,const Docs& docs)
{
    std::string path=docs.path(file);
    DocGraph* graphs[2]={&links,&embeds};
    for (int g=0; g<2; g++)
    {
        DynArray<GraphEdge> sources;
        graphs[g]->removeVertex(file,sources);
        for (int i=0; i<sources.size(); i++)
        {
            graphs[g]->addUnresolved(sources.get(i).other,path,sources.get(i).count);
        }
    }
}

template <class Docs>
bool LinkGraphs::embedCycle(int file,const DynArray<SavedChange>& changes,
        const Docs& docs,DynArray<int>& cycle) const
{
    std::string folder=folderOf(docs.path(file));
    for (int c=0; c<changes.size(); c++)
    {
        DynArray<std::string> targets=embedTargets(changes.get(c).newText,folder);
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
            if (embeds.reaches(to,file,cycle))
            {
                cycle.add(to);
                return true;
            }
        }
    }
    return false;
}

template <class Docs>
void LinkGraphs::printCycle(const DynArray<int>& cycle,const std::string& here,
        const Docs& docs) const
{
    std::cout<<"  ";
    for (int i=0; i<cycle.size(); i++)
    {
        if (i>0)
        {
            std::cout<<" -> ";
        }
        std::cout<<displayPath(docs.path(cycle.get(i)),here);
    }
    std::cout<<std::endl;
}

template <class Docs>
bool LinkGraphs::applySavedOps(int file,const DynArray<SavedChange>& changes,const std::string& action,
        const Docs& docs)
{
    DynArray<int> cycle;
    if (embedCycle(file,changes,docs,cycle))
    {
        std::cout<<"error: "<<action<<" rejected, it would create an embed cycle"<<std::endl;
        printCycle(cycle,folderOf(docs.path(file)),docs);
        return false;
    }
    std::string folder=folderOf(docs.path(file));
    for (int c=0; c<changes.size(); c++)
    {
        const SavedChange& change=changes.get(c);
        DynArray<std::string> gone;
        DynArray<std::string> added;
        diffTargets(linkTargets(change.oldText,folder),linkTargets(change.newText,folder),gone,
                added);
        countTargets(links,file,gone,-1,docs);
        countTargets(links,file,added,1,docs);

        DynArray<std::string> goneEmbeds;
        DynArray<std::string> addedEmbeds;
        diffTargets(embedTargets(change.oldText,folder),embedTargets(change.newText,folder),
                goneEmbeds,addedEmbeds);
        countTargets(embeds,file,goneEmbeds,-1,docs);
        countTargets(embeds,file,addedEmbeds,1,docs);
    }
    return true;
}

template <class Docs>
bool LinkGraphs::checkEmbed(int file,const std::string& name,const Docs& docs) const
{
    if (!validTarget(name))
    {
        std::cout<<"error: invalid name \""<<name<<"\""<<std::endl;
        return false;
    }
    std::string folder=folderOf(docs.path(file));
    int to=docs.findLive(absoluteTarget(name,folder));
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
    else if (embeds.reaches(to,file,cycle))
    {
        cycle.add(to);
        rejected=true;
    }
    if (rejected)
    {
        std::cout<<"error: embed rejected, it would create a cycle"<<std::endl;
        printCycle(cycle,folder,docs);
        return false;
    }
    return true;
}

template <class Docs>
void LinkGraphs::runBacklinks(int file,const std::string& here,const Docs& docs) const
{
    const DynArray<GraphEdge>& in=links.incoming(file);
    for (int i=0; i<in.size(); i++)
    {
        std::cout<<displayPath(docs.path(in.get(i).other),here)<<std::endl;
    }
}

template <class Docs>
void LinkGraphs::runRelated(int file,const std::string& rawHops,const std::string& here,
        const Docs& docs) const
{
    int hops=0;
    if (!parseHops(rawHops,hops))
    {
        std::cout<<"error: usage: related <h>"<<std::endl;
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
    distance.set(file,0);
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
                distance.set(next,distance.get(at)+1);
                std::cout<<distance.get(next)<<" "<<displayPath(docs.path(next),here)<<std::endl;
                queue.add(next);
            }
        }
    }
}

template <class Docs>
void LinkGraphs::runBroken(const std::string& here,const Docs& docs) const
{
    for (int d=0; d<docs.liveCount(); d++)
    {
        int file=docs.liveFileId(d);
        std::string source=displayPath(docs.path(file),here);
        const DynArray<UnresolvedTarget>& waitingLinks=links.unresolved(file);
        for (int i=0; i<waitingLinks.size(); i++)
        {
            std::cout<<source<<" -> "<<displayPath(waitingLinks.get(i).path,here)<<" (link)"
                 << std::endl;
        }
        const DynArray<UnresolvedTarget>& waitingEmbeds=embeds.unresolved(file);
        for (int i=0; i<waitingEmbeds.size(); i++)
        {
            std::cout<<source<<" -> "<<displayPath(waitingEmbeds.get(i).path,here)<<" (embed)"
                 << std::endl;
        }
    }
}

template <class Docs>
void LinkGraphs::runOrphans(const std::string& here,const Docs& docs) const
{
    for (int d=0; d<docs.liveCount(); d++)
    {
        int file=docs.liveFileId(d);
        if (links.incoming(file).isEmpty())
        {
            std::cout<<displayPath(docs.path(file),here)<<std::endl;
        }
    }
}

const int MAX_EMBED_LEVELS=8;

template <class Docs>
void expandLine(const std::string& text,const std::string& folder,int level,
        DynArray<int>& expanding,const Docs& docs)
{
    DynArray<std::string> targets=embedTargets(text,folder);
    std::string indent(4*level, ' ');
    for (int t=0; t<targets.size(); t++)
    {
        int file=docs.findLive(targets.get(t));
        if (file==-1)
        {
            continue;
        }
        if (isExpanding(expanding,file))
        {
            std::cout<<indent<<"[embed cycle skipped]"<<std::endl;
            continue;
        }
        expanding.add(file);
        std::string inner=folderOf(docs.path(file));
        for (int i=0; i<docs.workingLineCount(file); i++)
        {
            std::string author;
            std::string line;
            docs.workingLine(file,i,author,line);
            std::cout<<indent<<"["<<author<<"] "<<line<<std::endl;
            if (level<MAX_EMBED_LEVELS)
            {
                expandLine(line,inner,level+1,expanding,docs);
            }
        }
        expanding.remove();
    }
}

template <class Docs>
void LinkGraphs::printEmbeds(int file,const std::string& lineText,const Docs& docs) const
{
    DynArray<int> expanding;
    expanding.add(file);
    expandLine(lineText,folderOf(docs.path(file)),1,expanding,docs);
}

template <class Docs>
void LinkGraphs::rebuild(const Docs& docs)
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
        std::string folder=folderOf(docs.path(file));
        for (int i=0; i<docs.savedLineCount(file); i++)
        {
            std::string text=docs.savedLine(file,i);
            countTargets(links,file,linkTargets(text,folder),1,docs);
            countTargets(embeds,file,embedTargets(text,folder),1,docs);
        }
    }
}

template <class Docs>
bool sameGraph(const DocGraph& a,const DocGraph& b,const std::string& kind,
        const Docs& docs,std::string& why)
{
    int limit=a.idLimit()>b.idLimit()?a.idLimit():b.idLimit();
    for (int file=0; file<limit; file++)
    {
        if (a.hasVertex(file)!=b.hasVertex(file))
        {
            why=kind+" graph: vertex F"+std::to_string(file)+" differs";
            return false;
        }
        if (!a.hasVertex(file))
        {
            continue;
        }
        std::string name=docs.path(file);
        if (!sameEdges(a.outgoing(file),b.outgoing(file)))
        {
            why=kind+" graph: outgoing edges of "+name+" differ";
            return false;
        }
        if (!sameEdges(a.incoming(file),b.incoming(file)))
        {
            why=kind+" graph: incoming edges of "+name+" differ";
            return false;
        }
        if (!sameTargets(a.unresolved(file),b.unresolved(file)))
        {
            why=kind+" graph: unresolved list of "+name+" differs";
            return false;
        }
    }
    return true;
}

template <class Docs>
bool LinkGraphs::sameAs(const LinkGraphs& other,const Docs& docs,std::string& why) const
{
    return sameGraph(links,other.links, "link",docs,why) &&
            sameGraph(embeds,other.embeds, "embed",docs,why);
}

template <class Docs>
bool LinkGraphs::embedHasCycle(const Docs& docs) const
{
    DynArray<int> path;
    for (int d=0; d<docs.liveCount(); d++)
    {
        int from=docs.liveFileId(d);
        const DynArray<GraphEdge>& out=embeds.outgoing(from);
        for (int i=0; i<out.size(); i++)
        {
            if (out.get(i).other==from||embeds.reaches(out.get(i).other,from,path))
            {
                return true;
            }
        }
    }
    return false;
}
