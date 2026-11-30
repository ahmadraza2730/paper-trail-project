#pragma once

#include <string>
#include "foundation/DynArray.h"

struct GraphDocuments
{
    void* context;

    int (*liveCountFn)(void* context);
    int (*liveFileIdFn)(void* context, int i);

    int (*findLiveFn)(void* context, const std::string& path);

    std::string (*pathFn)(void* context, int file);

    int (*savedLineCountFn)(void* context, int file);
    std::string (*savedLineFn)(void* context, int file, int i);

    int (*workingLineCountFn)(void* context, int file);
    void (*workingLineFn)(void* context, int file, int i, std::string& author, std::string& text);

    int liveCount() const
    {
        return liveCountFn(context);
    }
    int liveFileId(int i) const
    {
        return liveFileIdFn(context, i);
    }
    int findLive(const std::string& p) const
    {
        return findLiveFn(context, p);
    }
    std::string path(int file) const
    {
        return pathFn(context, file);
    }
    int savedLineCount(int file) const
    {
        return savedLineCountFn(context, file);
    }
    std::string savedLine(int file, int i) const
    {
        return savedLineFn(context, file, i);
    }
    int workingLineCount(int file) const
    {
        return workingLineCountFn(context, file);
    }
    void workingLine(int file, int i, std::string& author, std::string& text) const
    {
        workingLineFn(context, file, i, author, text);
    }
};

DynArray<std::string> linkTargets(const std::string& text, const std::string& folder);
DynArray<std::string> embedTargets(const std::string& text, const std::string& folder);

bool validTarget(const std::string& name);

std::string folderOf(const std::string& path);

std::string displayPath(const std::string& path, const std::string& here);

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
    void removeVertex(int file, DynArray<GraphEdge>& sources);
    void clear();

    void addEdge(int from, int to, int count);
    void removeEdge(int from, int to, int count);
    void addUnresolved(int from, const std::string& path, int count);
    void removeUnresolved(int from, const std::string& path, int count);

    int takeUnresolved(int from, const std::string& path);

    const DynArray<GraphEdge>& outgoing(int file) const;
    const DynArray<GraphEdge>& incoming(int file) const;
    const DynArray<UnresolvedTarget>& unresolved(int file) const;
    int edgeCount(int from, int to) const;

    bool reaches(int start, int goal, DynArray<int>& path) const;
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

    void countTargets(DocGraph& graph, int file, const DynArray<std::string>& targets, int sign,
            const GraphDocuments& docs);
    void healAll(const GraphDocuments& docs);
    bool embedCycle(int file, const DynArray<SavedChange>& changes, const GraphDocuments& docs,
            DynArray<int>& cycle) const;
    void printCycle(const DynArray<int>& cycle, const std::string& here,
            const GraphDocuments& docs) const;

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

    void addDocument(int file, const GraphDocuments& docs);

    void removeDocument(int file, const GraphDocuments& docs);

    bool applySavedOps(int file, const DynArray<SavedChange>& changes, const std::string& action,
            const GraphDocuments& docs);

    bool checkEmbed(int file, const std::string& name, const GraphDocuments& docs) const;

    int linksOut(int file) const;
    int backlinkCount(int file) const;

    void runBacklinks(int file, const std::string& here, const GraphDocuments& docs) const;
    void runRelated(int file, const std::string& rawHops, const std::string& here,
            const GraphDocuments& docs) const;
    void runBroken(const std::string& here, const GraphDocuments& docs) const;
    void runOrphans(const std::string& here, const GraphDocuments& docs) const;

    void printEmbeds(int file, const std::string& lineText, const GraphDocuments& docs) const;

    void rebuild(const GraphDocuments& docs);
    bool sameAs(const LinkGraphs& other, const GraphDocuments& docs, std::string& why) const;
    bool embedHasCycle(const GraphDocuments& docs) const;
};
