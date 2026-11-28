#include "graph/DocGraph.h"
#include "foundation/RingQueue.h"
#include "foundation/Stack.h"
#include <iostream>

using namespace std;

// ---------- markup ----------

// same rule as the explorer: 1 to 32 letters, digits, ., _, - and not ".."
static bool validName(const string& name) {
    if (name.length() < 1 || name.length() > 32 || name == "..") {
        return false;
    }
    for (int i = 0; i < (int)name.length(); i++) {
        char c = name[i];
        bool letter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        bool digit = c >= '0' && c <= '9';
        if (!letter && !digit && c != '.' && c != '_' && c != '-') {
            return false;
        }
    }
    return true;
}

bool validTarget(const string& name) {
    if (name.empty() || name[0] != '/') {
        return validName(name);
    }
    //absolute path: every part between slashes must be a name
    int start = 1;
    while (true) {
        size_t slash = name.find('/', start);
        int end = slash == string::npos ? (int)name.length() : (int)slash;
        if (!validName(name.substr(start, end - start))) {
            return false;
        }
        if (slash == string::npos) {
            return true;
        }
        start = end + 1;
    }
}

string folderOf(const string& path) {
    size_t slash = path.rfind('/');
    if (slash == string::npos || slash == 0) {
        return "/";
    }
    return path.substr(0, slash);
}

string displayPath(const string& path, const string& here) {
    if (folderOf(path) == here) {
        return path.substr(path.rfind('/') + 1);
    }
    return path;
}

// a name is looked up in the folder of the document holding the line
static string absoluteTarget(const string& name, const string& folder) {
    if (name[0] == '/') {
        return name;
    }
    if (folder == "/") {
        return "/" + name;
    }
    return folder + "/" + name;
}

// every open...close pair whose inside is a valid target, left to right
static DynArray<string> findMarkup(const string& text, const string& open, const string& close,
                                   const string& folder) {
    DynArray<string> targets;
    int n = (int)text.length();
    int i = 0;
    while (i < n) {
        if (text.compare(i, open.length(), open) == 0) {
            int inside = i + (int)open.length();
            size_t end = text.find(close, inside);
            if (end == string::npos) {
                break;
            }
            string name = text.substr(inside, (int)end - inside);
            if (validTarget(name)) {
                targets.add(absoluteTarget(name, folder));
                i = (int)end + (int)close.length();
                continue;
            }
        }
        //not markup here: [[my notes]] stays plain text, try the next character
        i++;
    }
    return targets;
}

DynArray<string> linkTargets(const string& text, const string& folder) {
    return findMarkup(text, "[[", "]]", folder);
}

DynArray<string> embedTargets(const string& text, const string& folder) {
    return findMarkup(text, "{{embed:", "}}", folder);
}

// ---------- one directed graph ----------

// removes item i and shifts the later items left, so the order is kept
template <typename T>
static void removeAt(DynArray<T>& list, int i) {
    for (int j = i; j + 1 < list.size(); j++) {
        list.set(j, list.get(j + 1));
    }
    list.remove();
}

static int findEdge(const DynArray<GraphEdge>& list, int other) {
    for (int i = 0; i < list.size(); i++) {
        if (list.get(i).other == other) {
            return i;
        }
    }
    return -1;
}

static int findTarget(const DynArray<UnresolvedTarget>& list, const string& path) {
    for (int i = 0; i < list.size(); i++) {
        if (list.get(i).path == path) {
            return i;
        }
    }
    return -1;
}

// adds count to the edge to other, creating it at the end of the list if new
static void bumpEdge(DynArray<GraphEdge>& list, int other, int count) {
    int i = findEdge(list, other);
    if (i == -1) {
        GraphEdge edge = {other, count};
        list.add(edge);
    } else {
        list.get(i).count += count;
    }
}

// takes count off the edge to other, removing it when it reaches 0
static void dropEdge(DynArray<GraphEdge>& list, int other, int count) {
    int i = findEdge(list, other);
    if (i == -1) {
        return;
    }
    list.get(i).count -= count;
    if (list.get(i).count <= 0) {
        removeAt(list, i);
    }
}

DocGraph::DocGraph() {}

DocGraph::~DocGraph() {
    clear();
}

DocGraph::Vertex* DocGraph::vertex(int file) const {
    if (file < 0 || file >= vertices.size()) {
        return nullptr;
    }
    return vertices.get(file);
}

bool DocGraph::hasVertex(int file) const {
    return vertex(file) != nullptr;
}

int DocGraph::idLimit() const {
    return vertices.size();
}

void DocGraph::addVertex(int file) {
    while (vertices.size() <= file) {
        vertices.add(nullptr);
    }
    if (vertices.get(file) == nullptr) {
        vertices.set(file, new Vertex());
    }
}

void DocGraph::removeVertex(int file, DynArray<GraphEdge>& sources) {
    Vertex* v = vertex(file);
    if (v == nullptr) {
        return;
    }
    //its outgoing edges disappear from the targets' backlinks
    for (int i = 0; i < v->out.size(); i++) {
        int to = v->out.get(i).other;
        if (to != file) {
            dropEdge(vertex(to)->in, file, v->out.get(i).count);
        }
    }
    //edges pointing at it disappear from the sources' outgoing lists
    for (int i = 0; i < v->in.size(); i++) {
        GraphEdge edge = v->in.get(i);
        if (edge.other != file) {
            dropEdge(vertex(edge.other)->out, file, edge.count);
            sources.add(edge);
        }
    }
    delete v;
    vertices.set(file, nullptr);
}

void DocGraph::clear() {
    for (int i = 0; i < vertices.size(); i++) {
        delete vertices.get(i);
    }
    vertices.clear();
}

void DocGraph::addEdge(int from, int to, int count) {
    bumpEdge(vertex(from)->out, to, count);
    bumpEdge(vertex(to)->in, from, count);
}

void DocGraph::removeEdge(int from, int to, int count) {
    dropEdge(vertex(from)->out, to, count);
    dropEdge(vertex(to)->in, from, count);
}

void DocGraph::addUnresolved(int from, const string& path, int count) {
    DynArray<UnresolvedTarget>& list = vertex(from)->unresolved;
    int i = findTarget(list, path);
    if (i == -1) {
        UnresolvedTarget target = {path, count};
        list.add(target);
    } else {
        list.get(i).count += count;
    }
}

void DocGraph::removeUnresolved(int from, const string& path, int count) {
    DynArray<UnresolvedTarget>& list = vertex(from)->unresolved;
    int i = findTarget(list, path);
    if (i == -1) {
        return;
    }
    list.get(i).count -= count;
    if (list.get(i).count <= 0) {
        removeAt(list, i);
    }
}

int DocGraph::takeUnresolved(int from, const string& path) {
    DynArray<UnresolvedTarget>& list = vertex(from)->unresolved;
    int i = findTarget(list, path);
    if (i == -1) {
        return 0;
    }
    int count = list.get(i).count;
    removeAt(list, i);
    return count;
}

const DynArray<GraphEdge>& DocGraph::outgoing(int file) const {
    Vertex* v = vertex(file);
    return v == nullptr ? noEdges : v->out;
}

const DynArray<GraphEdge>& DocGraph::incoming(int file) const {
    Vertex* v = vertex(file);
    return v == nullptr ? noEdges : v->in;
}

const DynArray<UnresolvedTarget>& DocGraph::unresolved(int file) const {
    Vertex* v = vertex(file);
    return v == nullptr ? noTargets : v->unresolved;
}

int DocGraph::edgeCount(int from, int to) const {
    const DynArray<GraphEdge>& list = outgoing(from);
    int i = findEdge(list, to);
    return i == -1 ? 0 : list.get(i).count;
}

// one entry on the DFS stack: a vertex and the vertex we reached it from
struct DfsStep {
    int node;
    int from;
};

bool DocGraph::reaches(int start, int goal, DynArray<int>& path) const {
    path.clear();
    if (!hasVertex(start)) {
        return false;
    }
    DynArray<bool> visited;
    DynArray<int> parent;
    for (int i = 0; i < vertices.size(); i++) {
        visited.add(false);
        parent.add(-1);
    }
    Stack<DfsStep> stack;
    DfsStep first = {start, -1};
    stack.push(first);
    while (!stack.isEmpty()) {
        DfsStep step = stack.pop();
        if (visited.get(step.node)) {
            continue;
        }
        visited.set(step.node, true);
        parent.set(step.node, step.from);
        if (step.node == goal) {
            //walk the parents back from goal, then reverse into start..goal
            DynArray<int> back;
            for (int at = goal; at != -1; at = parent.get(at)) {
                back.add(at);
            }
            for (int i = back.size() - 1; i >= 0; i--) {
                path.add(back.get(i));
            }
            return true;
        }
        //push in reverse so the first edge is explored first
        const DynArray<GraphEdge>& out = outgoing(step.node);
        for (int i = out.size() - 1; i >= 0; i--) {
            if (!visited.get(out.get(i).other)) {
                DfsStep next = {out.get(i).other, step.node};
                stack.push(next);
            }
        }
    }
    return false;
}

// ---------- the link graph and the embed graph together ----------

// +1 or -1 for every target: an edge if the target is a live document,
// otherwise an unresolved entry
void LinkGraphs::countTargets(DocGraph& graph, int file, const DynArray<string>& targets, int sign,
                              const GraphDocuments& docs) {
    for (int i = 0; i < targets.size(); i++) {
        const string& path = targets.get(i);
        int to = docs.findLive(path);
        if (to != -1 && graph.hasVertex(to)) {
            if (sign > 0) {
                graph.addEdge(file, to, 1);
            } else {
                graph.removeEdge(file, to, 1);
            }
        } else {
            if (sign > 0) {
                graph.addUnresolved(file, path, 1);
            } else {
                graph.removeUnresolved(file, path, 1);
            }
        }
    }
}

// splits old and new targets into "only in old" and "only in new", matching
// equal targets one to one, so an edge kept by an edit is never touched
static void diffTargets(const DynArray<string>& oldTargets, const DynArray<string>& newTargets,
                        DynArray<string>& gone, DynArray<string>& added) {
    DynArray<bool> used;
    for (int j = 0; j < newTargets.size(); j++) {
        used.add(false);
    }
    for (int i = 0; i < oldTargets.size(); i++) {
        bool matched = false;
        for (int j = 0; j < newTargets.size() && !matched; j++) {
            if (!used.get(j) && newTargets.get(j) == oldTargets.get(i)) {
                used.set(j, true);
                matched = true;
            }
        }
        if (!matched) {
            gone.add(oldTargets.get(i));
        }
    }
    for (int j = 0; j < newTargets.size(); j++) {
        if (!used.get(j)) {
            added.add(newTargets.get(j));
        }
    }
}

// turns every unresolved target that names a live document into an edge
void LinkGraphs::healAll(const GraphDocuments& docs) {
    DocGraph* graphs[2] = {&links, &embeds};
    for (int g = 0; g < 2; g++) {
        DocGraph& graph = *graphs[g];
        for (int d = 0; d < docs.liveCount(); d++) {
            int from = docs.liveFileId(d);
            if (!graph.hasVertex(from)) {
                continue;
            }
            //copy first: entries are taken out of the list as they heal
            DynArray<UnresolvedTarget> waiting = graph.unresolved(from);
            for (int i = 0; i < waiting.size(); i++) {
                int to = docs.findLive(waiting.get(i).path);
                if (to != -1 && graph.hasVertex(to)) {
                    int count = graph.takeUnresolved(from, waiting.get(i).path);
                    graph.addEdge(from, to, count);
                }
            }
        }
    }
}

void LinkGraphs::addDocument(int file, const GraphDocuments& docs) {
    links.addVertex(file);
    embeds.addVertex(file);
    string folder = folderOf(docs.path(file));
    for (int i = 0; i < docs.savedLineCount(file); i++) {
        string text = docs.savedLine(file, i);
        countTargets(links, file, linkTargets(text, folder), 1, docs);
        countTargets(embeds, file, embedTargets(text, folder), 1, docs);
    }
    healAll(docs);
}

void LinkGraphs::removeDocument(int file, const GraphDocuments& docs) {
    string path = docs.path(file);
    DocGraph* graphs[2] = {&links, &embeds};
    for (int g = 0; g < 2; g++) {
        DynArray<GraphEdge> sources;
        graphs[g]->removeVertex(file, sources);
        //whoever pointed at it now has an unresolved target with the same count
        for (int i = 0; i < sources.size(); i++) {
            graphs[g]->addUnresolved(sources.get(i).other, path, sources.get(i).count);
        }
    }
}

// Would the embeds added by these ops close a cycle? An embed u -> v closes a
// cycle when v can already reach u. The ops only change u's own outgoing
// edges, and a DFS looking for u stops as soon as it reaches u, so u's
// outgoing edges never change the answer. That means checking every new
// target against the current graph gives the same result as adding the
// edges one at a time and rolling back on failure, without the rollback.
// A target u already embeds passes: the graph has no cycle, so v cannot
// reach u.
bool LinkGraphs::embedCycle(int file, const DynArray<SavedChange>& changes,
                            const GraphDocuments& docs, DynArray<int>& cycle) const {
    string folder = folderOf(docs.path(file));
    for (int c = 0; c < changes.size(); c++) {
        DynArray<string> targets = embedTargets(changes.get(c).newText, folder);
        for (int i = 0; i < targets.size(); i++) {
            int to = docs.findLive(targets.get(i));
            if (to == -1 || !embeds.hasVertex(to)) {
                continue;  //an unresolved embed cannot be part of a cycle
            }
            if (to == file) {
                cycle.clear();
                cycle.add(file);
                cycle.add(file);
                return true;
            }
            if (embeds.reaches(to, file, cycle)) {
                cycle.add(to);  //close the loop: v -> ... -> u -> v
                return true;
            }
        }
    }
    return false;
}

void LinkGraphs::printCycle(const DynArray<int>& cycle, const string& here,
                            const GraphDocuments& docs) const {
    //two leading spaces, then a.txt -> b.txt -> a.txt
    cout << "  ";
    for (int i = 0; i < cycle.size(); i++) {
        if (i > 0) {
            cout << " -> ";
        }
        cout << displayPath(docs.path(cycle.get(i)), here);
    }
    cout << endl;
}

bool LinkGraphs::applySavedOps(int file, const DynArray<SavedChange>& changes, const string& action,
                               const GraphDocuments& docs) {
    DynArray<int> cycle;
    if (embedCycle(file, changes, docs, cycle)) {
        cout << "error: " << action << " rejected, it would create an embed cycle" << endl;
        printCycle(cycle, folderOf(docs.path(file)), docs);
        return false;
    }
    string folder = folderOf(docs.path(file));
    for (int c = 0; c < changes.size(); c++) {
        const SavedChange& change = changes.get(c);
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

bool LinkGraphs::checkEmbed(int file, const string& name, const GraphDocuments& docs) const {
    if (!validTarget(name)) {
        cout << "error: invalid name \"" << name << "\"" << endl;
        return false;
    }
    string folder = folderOf(docs.path(file));
    int to = docs.findLive(absoluteTarget(name, folder));
    if (to == -1 || !embeds.hasVertex(to)) {
        return true;  //embedding a document that does not exist yet is allowed
    }
    DynArray<int> cycle;
    bool rejected = false;
    if (to == file) {
        //embedding a document in itself
        cycle.add(file);
        cycle.add(file);
        rejected = true;
    } else if (embeds.reaches(to, file, cycle)) {
        cycle.add(to);
        rejected = true;
    }
    if (rejected) {
        cout << "error: embed rejected, it would create a cycle" << endl;
        printCycle(cycle, folder, docs);
        return false;
    }
    return true;
}

int LinkGraphs::linksOut(int file) const {
    return links.outgoing(file).size();
}

int LinkGraphs::backlinkCount(int file) const {
    return links.incoming(file).size();
}

// ---------- queries ----------

void LinkGraphs::runBacklinks(int file, const string& here, const GraphDocuments& docs) const {
    const DynArray<GraphEdge>& in = links.incoming(file);
    for (int i = 0; i < in.size(); i++) {
        cout << displayPath(docs.path(in.get(i).other), here) << endl;
    }
}

// h must be a whole number 0 or more
static bool parseHops(const string& raw, int& hops) {
    if (raw.empty() || raw.length() > 9) {
        return false;
    }
    hops = 0;
    for (int i = 0; i < (int)raw.length(); i++) {
        if (raw[i] < '0' || raw[i] > '9') {
            return false;
        }
        hops = hops * 10 + (raw[i] - '0');
    }
    return true;
}

void LinkGraphs::runRelated(int file, const string& rawHops, const string& here,
                            const GraphDocuments& docs) const {
    int hops = 0;
    if (!parseHops(rawHops, hops)) {
        cout << "error: usage: related <h>" << endl;
        return;
    }
    if (!links.hasVertex(file)) {
        return;
    }
    //distance from file, -1 = not seen yet
    DynArray<int> distance;
    for (int i = 0; i < links.idLimit(); i++) {
        distance.add(-1);
    }
    RingQueue<int> queue;
    distance.set(file, 0);
    queue.add(file);
    while (!queue.isEmpty()) {
        int at = queue.remove();
        if (distance.get(at) == hops) {
            continue;  //going further would pass h links
        }
        const DynArray<GraphEdge>& out = links.outgoing(at);
        for (int i = 0; i < out.size(); i++) {
            int next = out.get(i).other;
            if (distance.get(next) == -1) {
                distance.set(next, distance.get(at) + 1);
                cout << distance.get(next) << " " << displayPath(docs.path(next), here) << endl;
                queue.add(next);
            }
        }
    }
}

void LinkGraphs::runBroken(const string& here, const GraphDocuments& docs) const {
    for (int d = 0; d < docs.liveCount(); d++) {
        int file = docs.liveFileId(d);
        string source = displayPath(docs.path(file), here);
        const DynArray<UnresolvedTarget>& waitingLinks = links.unresolved(file);
        for (int i = 0; i < waitingLinks.size(); i++) {
            cout << source << " -> " << displayPath(waitingLinks.get(i).path, here) << " (link)"
                 << endl;
        }
        const DynArray<UnresolvedTarget>& waitingEmbeds = embeds.unresolved(file);
        for (int i = 0; i < waitingEmbeds.size(); i++) {
            cout << source << " -> " << displayPath(waitingEmbeds.get(i).path, here) << " (embed)"
                 << endl;
        }
    }
}

void LinkGraphs::runOrphans(const string& here, const GraphDocuments& docs) const {
    for (int d = 0; d < docs.liveCount(); d++) {
        int file = docs.liveFileId(d);
        if (links.incoming(file).isEmpty()) {
            cout << displayPath(docs.path(file), here) << endl;
        }
    }
}

// ---------- show ----------

static bool isExpanding(const DynArray<int>& expanding, int file) {
    for (int i = 0; i < expanding.size(); i++) {
        if (expanding.get(i) == file) {
            return true;
        }
    }
    return false;
}

static const int MAX_EMBED_LEVELS = 8;

// prints the documents embedded in one line at nesting level `level`;
// expanding holds the documents whose expansion is in progress
static void expandLine(const string& text, const string& folder, int level,
                       DynArray<int>& expanding, const GraphDocuments& docs) {
    DynArray<string> targets = embedTargets(text, folder);
    string indent(4 * level, ' ');
    for (int t = 0; t < targets.size(); t++) {
        int file = docs.findLive(targets.get(t));
        if (file == -1) {
            continue;  //unresolved: nothing to show
        }
        if (isExpanding(expanding, file)) {
            cout << indent << "[embed cycle skipped]" << endl;
            continue;
        }
        expanding.add(file);
        string inner = folderOf(docs.path(file));
        for (int i = 0; i < docs.workingLineCount(file); i++) {
            string author;
            string line;
            docs.workingLine(file, i, author, line);
            cout << indent << "[" << author << "] " << line << endl;
            if (level < MAX_EMBED_LEVELS) {
                expandLine(line, inner, level + 1, expanding, docs);
            }
        }
        expanding.remove();
    }
}

void LinkGraphs::printEmbeds(int file, const string& lineText, const GraphDocuments& docs) const {
    DynArray<int> expanding;
    expanding.add(file);
    expandLine(lineText, folderOf(docs.path(file)), 1, expanding, docs);
}

// ---------- invariant checker support ----------

void LinkGraphs::rebuild(const GraphDocuments& docs) {
    links.clear();
    embeds.clear();
    //every vertex first, so each target resolves the same way the engine did
    for (int d = 0; d < docs.liveCount(); d++) {
        links.addVertex(docs.liveFileId(d));
        embeds.addVertex(docs.liveFileId(d));
    }
    for (int d = 0; d < docs.liveCount(); d++) {
        int file = docs.liveFileId(d);
        string folder = folderOf(docs.path(file));
        for (int i = 0; i < docs.savedLineCount(file); i++) {
            string text = docs.savedLine(file, i);
            countTargets(links, file, linkTargets(text, folder), 1, docs);
            countTargets(embeds, file, embedTargets(text, folder), 1, docs);
        }
    }
}

static bool sameEdges(const DynArray<GraphEdge>& a, const DynArray<GraphEdge>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (int i = 0; i < a.size(); i++) {
        int j = findEdge(b, a.get(i).other);
        if (j == -1 || b.get(j).count != a.get(i).count) {
            return false;
        }
    }
    return true;
}

static bool sameTargets(const DynArray<UnresolvedTarget>& a, const DynArray<UnresolvedTarget>& b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (int i = 0; i < a.size(); i++) {
        int j = findTarget(b, a.get(i).path);
        if (j == -1 || b.get(j).count != a.get(i).count) {
            return false;
        }
    }
    return true;
}

static bool sameGraph(const DocGraph& a, const DocGraph& b, const string& kind,
                      const GraphDocuments& docs, string& why) {
    int limit = a.idLimit() > b.idLimit() ? a.idLimit() : b.idLimit();
    for (int file = 0; file < limit; file++) {
        if (a.hasVertex(file) != b.hasVertex(file)) {
            why = kind + " graph: vertex F" + to_string(file) + " differs";
            return false;
        }
        if (!a.hasVertex(file)) {
            continue;
        }
        string name = docs.path(file);
        if (!sameEdges(a.outgoing(file), b.outgoing(file))) {
            why = kind + " graph: outgoing edges of " + name + " differ";
            return false;
        }
        if (!sameEdges(a.incoming(file), b.incoming(file))) {
            why = kind + " graph: incoming edges of " + name + " differ";
            return false;
        }
        if (!sameTargets(a.unresolved(file), b.unresolved(file))) {
            why = kind + " graph: unresolved list of " + name + " differs";
            return false;
        }
    }
    return true;
}

bool LinkGraphs::sameAs(const LinkGraphs& other, const GraphDocuments& docs, string& why) const {
    return sameGraph(links, other.links, "link", docs, why) &&
           sameGraph(embeds, other.embeds, "embed", docs, why);
}

bool LinkGraphs::embedHasCycle(const GraphDocuments& docs) const {
    DynArray<int> path;
    for (int d = 0; d < docs.liveCount(); d++) {
        int from = docs.liveFileId(d);
        const DynArray<GraphEdge>& out = embeds.outgoing(from);
        for (int i = 0; i < out.size(); i++) {
            if (out.get(i).other == from || embeds.reaches(out.get(i).other, from, path)) {
                return true;
            }
        }
    }
    return false;
}
