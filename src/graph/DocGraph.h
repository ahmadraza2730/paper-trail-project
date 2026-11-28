#pragma once

#include <string>
#include "foundation/DynArray.h"

// Links and embeds (spec Sections 5.8 and 5.9).
//
// How it fits together:
//   1. Markup. [[name]] is a link and {{embed:name}} is an embed. name is a
//      document in the same folder as the document holding the line, or an
//      absolute path such as /university/notes.txt. Anything else, such as
//      [[my notes]] or [[../x.txt]], is ordinary text.
//   2. Two graphs with the same shape: the link graph and the embed graph.
//      Each live document is a vertex with two adjacency lists (dynamic
//      arrays): outgoing edges and incoming edges. An edge is (other FileID,
//      count), because a document can name the same target more than once.
//      A target that is not a live document goes to the source's unresolved
//      list instead, keyed by its absolute path.
//   3. The graphs follow SAVED text. On save and merge the document code calls
//      applySavedOps with the old and new text of every saved op; counts go
//      up and down and an edge whose count reaches 0 is removed.
//   4. new, fork and restore call addDocument: the document's saved text is
//      scanned, then every unresolved list is checked again so links that
//      waited for this document turn into edges. rm calls removeDocument:
//      the vertex goes, and links that pointed at it become unresolved.
//   5. backlinks, related (BFS with a ring queue), broken and orphans read
//      the link graph. embed, save and merge use a DFS with an explicit stack
//      on the embed graph so an embed cycle can never be created. show uses
//      printEmbeds to expand embed lines.
//
// The graphs do not own the documents. They reach them through the struct
// below: plain function pointers plus a context pointer (no virtual
// functions). The engine fills it in once, pointing context at whatever
// object holds the explorer and the documents, so that code plugs in
// without the graph code changing.

// What the graphs need from the explorer and the documents.
struct GraphDocuments {
    void* context;  // passed back as the first argument of every function

    // Live documents (not in the bin), in FileID order.
    int (*liveCountFn)(void* context);
    int (*liveFileIdFn)(void* context, int i);

    // Path table lookup: the FileID of the live document at this absolute
    // path, or -1 if there is none.
    int (*findLiveFn)(void* context, const std::string& path);

    // Absolute path of a document, such as /food/menu.txt or /notes.txt.
    std::string (*pathFn)(void* context, int file);

    // Saved text (the head commit), used to rescan a document. i is 0-based.
    int (*savedLineCountFn)(void* context, int file);
    std::string (*savedLineFn)(void* context, int file, int i);

    // Working text, used by show to expand embeds. i is 0-based.
    int (*workingLineCountFn)(void* context, int file);
    void (*workingLineFn)(void* context, int file, int i, std::string& author, std::string& text);

    // Short calls so the graph code reads docs.findLive(path).
    int liveCount() const { return liveCountFn(context); }
    int liveFileId(int i) const { return liveFileIdFn(context, i); }
    int findLive(const std::string& p) const { return findLiveFn(context, p); }
    std::string path(int file) const { return pathFn(context, file); }
    int savedLineCount(int file) const { return savedLineCountFn(context, file); }
    std::string savedLine(int file, int i) const { return savedLineFn(context, file, i); }
    int workingLineCount(int file) const { return workingLineCountFn(context, file); }
    void workingLine(int file, int i, std::string& author, std::string& text) const {
        workingLineFn(context, file, i, author, text);
    }
};

// ---------- markup ----------

// The targets named in one line, in the order they appear, as absolute paths.
// folder is the folder of the document holding the line ("/" for the root).
// A target named twice appears twice.
DynArray<std::string> linkTargets(const std::string& text, const std::string& folder);
DynArray<std::string> embedTargets(const std::string& text, const std::string& folder);

// True if name is a valid link or embed target: a name (1 to 32 letters,
// digits, ., _, -) or an absolute path made of such names.
bool validTarget(const std::string& name);

// "/food/menu.txt" -> "/food", "/notes.txt" -> "/".
std::string folderOf(const std::string& path);

// How a document is printed: by name if it is in folder here, otherwise by
// absolute path.
std::string displayPath(const std::string& path, const std::string& here);

// ---------- one directed graph ----------

struct GraphEdge {
    int other;  // FileID at the other end
    int count;  // how many times the source's saved text names it
};

struct UnresolvedTarget {
    std::string path;  // absolute path that is not a live document
    int count;
};

// A directed graph with counted edges and unresolved lists, one vertex per
// live document. Used twice: once for links and once for embeds.
class DocGraph {
private:
    struct Vertex {
        DynArray<GraphEdge> out;  // in the order the edges were first created
        DynArray<GraphEdge> in;   // backlinks, also in creation order
        DynArray<UnresolvedTarget> unresolved;
    };

    DynArray<Vertex*> vertices;  // indexed by FileID; nullptr if not a vertex
    DynArray<GraphEdge> noEdges;  // returned for a FileID that is not a vertex
    DynArray<UnresolvedTarget> noTargets;

    Vertex* vertex(int file) const;

public:
    DocGraph();
    ~DocGraph();
    DocGraph(const DocGraph&) = delete;
    DocGraph& operator=(const DocGraph&) = delete;

    bool hasVertex(int file) const;
    // One more than the largest FileID ever added (for arrays indexed by FileID).
    int idLimit() const;
    void addVertex(int file);
    // Removes a vertex and every edge touching it. The FileIDs of the
    // documents that had an edge into it are added to sources (in the order
    // of its incoming list) with their counts, so the caller can turn those
    // edges into unresolved targets.
    void removeVertex(int file, DynArray<GraphEdge>& sources);
    void clear();

    // Count changes. An edge or entry is created at count 1 and removed at 0.
    void addEdge(int from, int to, int count);
    void removeEdge(int from, int to, int count);
    void addUnresolved(int from, const std::string& path, int count);
    void removeUnresolved(int from, const std::string& path, int count);

    // Takes path out of from's unresolved list and returns its count (0 if
    // the path is not there).
    int takeUnresolved(int from, const std::string& path);

    const DynArray<GraphEdge>& outgoing(int file) const;
    const DynArray<GraphEdge>& incoming(int file) const;
    const DynArray<UnresolvedTarget>& unresolved(int file) const;
    int edgeCount(int from, int to) const;

    // Iterative DFS from start along outgoing edges with an explicit stack.
    // Returns true if goal is reached and sets path to the FileIDs from start
    // to goal.
    bool reaches(int start, int goal, DynArray<int>& path) const;
};

// ---------- the link graph and the embed graph together ----------

// One old/new text pair from a saved op. InsertLine has empty oldText,
// DeleteLine has empty newText, EditLine has both.
struct SavedChange {
    std::string oldText;
    std::string newText;
};

class LinkGraphs {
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
    LinkGraphs() {}
    LinkGraphs(const LinkGraphs&) = delete;
    LinkGraphs& operator=(const LinkGraphs&) = delete;

    const DocGraph& linkGraph() const { return links; }
    const DocGraph& embedGraph() const { return embeds; }

    // new, fork, restore: the document is live now. Scans its saved text,
    // then turns every unresolved target that names a live document into an
    // edge.
    void addDocument(int file, const GraphDocuments& docs);

    // rm: call while the document is still at its old path. Its edges go,
    // and the links and embeds that pointed at it become unresolved.
    void removeDocument(int file, const GraphDocuments& docs);

    // save and merge: the old and new text of every saved op of file.
    // action is "save" or "merge". If an embed the ops add would create a
    // cycle, prints the error and the cycle, changes nothing and returns
    // false (the document stays staged).
    bool applySavedOps(int file, const DynArray<SavedChange>& changes, const std::string& action,
                       const GraphDocuments& docs);

    // as <author> embed <name>: the dry-run check. Returns true if the line
    // {{embed:name}} may be staged; otherwise prints the error.
    bool checkEmbed(int file, const std::string& name, const GraphDocuments& docs) const;

    // Numbers for the status line under show.
    int linksOut(int file) const;
    int backlinkCount(int file) const;

    // The queries. here is the folder used to decide how names are printed
    // (the current document's folder, or the current folder if none is open).
    void runBacklinks(int file, const std::string& here, const GraphDocuments& docs) const;
    void runRelated(int file, const std::string& rawHops, const std::string& here,
                    const GraphDocuments& docs) const;
    void runBroken(const std::string& here, const GraphDocuments& docs) const;
    void runOrphans(const std::string& here, const GraphDocuments& docs) const;

    // show: after printing a numbered line of file, prints the expansion of
    // the embeds in that line, indented four spaces per level.
    void printEmbeds(int file, const std::string& lineText, const GraphDocuments& docs) const;

    // For the invariant checker: rebuilds both graphs from the saved text of
    // every live document, so a checker can compare against a fresh copy.
    void rebuild(const GraphDocuments& docs);
    // True if both graphs hold the same edges, counts and unresolved lists as
    // other's (edge order is ignored). Otherwise sets why.
    bool sameAs(const LinkGraphs& other, const GraphDocuments& docs, std::string& why) const;
    // True if the embed graph has a cycle (it never should).
    bool embedHasCycle(const GraphDocuments& docs) const;
};
