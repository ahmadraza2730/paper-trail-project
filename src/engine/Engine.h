#pragma once

#include <istream>
#include <string>
#include "document/Document.h"
#include "explorer/Explorer.h"
#include "filters/Blocklist.h"
#include "foundation/DynArray.h"
#include "graph/DocGraph.h"
#include "history/CommitDag.h"
#include "history/Queries.h"
#include "search/BPlusTree.h"
#include "search/Search.h"

// The engine ties the parts together. The explorer owns the folder tree; the
// engine owns everything a document has besides its place in that tree:
//   - one Document per FileID (saved text, working text, head commit),
//   - the commit DAG and the global LineID counter,
//   - the B+ tree word index and the link and embed graphs, which follow
//     SAVED text, so they are updated on save, merge, fork, rm, restore and
//     emptybin (spec Section 3.4).
//
struct InvariantFailure;

// Where merge reads its keep / take / abort answers from: the keyboard, the
// next script line, or the fuzzer's random generator. nextFn returns false
// when there is nothing left (the merge is then aborted). echo prints each
// answer after the prompt, as a script transcript shows it.
struct AnswerSource {
    void* context;
    bool (*nextFn)(void* context, std::string& answer);
    bool echo;
};

// The console turns a typed line into one call below. Every call prints its
// own result or error.
class Engine {
private:
    Explorer& explorer;
    Blocklist& blocklist;
    CommitDag dag;
    int nextLineId;
    BPlusTree index;
    LinkGraphs graphs;
    AncestorStamps stamps;
    DynArray<Document*> docs;  // docs.get(fileId), nullptr if none
    DynArray<Node*> nodes;     // nodes.get(fileId), the explorer node
    DynArray<int> live;        // FileIDs of live documents, ascending
    GraphDocuments graphDocs;
    SearchDocuments searchDocs;

    // ---------- helpers ----------
    void refreshLive();
    void store(int fileId, Node* node, Document* doc);
    Document* docOf(int fileId) const;
    Document* openDocument(Node*& node);   // prints the error if none is open
    Document* findDocument(const std::string& name, Node*& node);  // by name or path
    bool validAuthor(const std::string& author);
    bool readLineNumber(const std::string& raw, int& n);
    void updateNode(int fileId);
    void indexSavedLines(int fileId, bool add);
    void indexOps(int fileId, const DynArray<Op>& ops);
    void changesOf(const DynArray<Op>& ops, DynArray<SavedChange>& changes);
    void printLine(int fileId, int n, bool expandEmbeds);
    std::string here();

    // ---------- adapters for search and the graphs (function pointers) ----------
    static int liveCountOf(void* context);
    static int liveFileIdOf(void* context, int i);
    static int findLiveOf(void* context, const std::string& path);
    static std::string pathOf(void* context, int file);
    static std::string nameOf(void* context, int file);
    static int savedLineCountOf(void* context, int file);
    static std::string savedLineOf(void* context, int file, int i);
    static int workingLineCountOf(void* context, int file);
    static void workingLineOf(void* context, int file, int i, std::string& author,
                              std::string& text);
    static const BloomFilter* headFilterOf(void* context, int file);
    static bool workingLineById(void* context, int file, int line, int& number,
                                std::string& author, std::string& text);
    static bool commonAncestorOf(int fileA, int fileB, std::string& commitName, void* context);

public:
    Engine(Explorer& explorer, Blocklist& blocklist);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // explorer commands that also touch documents
    void newDocument(const std::string& name, int tick);
    void rm(const std::string& name);
    void restore(const std::string& number);
    void emptyBin();

    // editing (as <author> ...)
    void add(const std::string& author, const std::string& text);
    void insert(const std::string& author, const std::string& rawN, const std::string& text);
    void edit(const std::string& author, const std::string& rawN, const std::string& text);
    void erase(const std::string& author, const std::string& rawN);
    void embed(const std::string& author, const std::string& name);

    // reading
    void show();
    void authors();
    void tac(const std::string& name);

    // staging and history
    void save(int tick);
    void discard();
    void log();
    void view(const std::string& commit);
    void fork(const std::string& source, const std::string& newName, int tick);
    void common(const std::string& a, const std::string& b);
    // Conflict answers come from answers (keyboard, script or fuzzer).
    void merge(const std::string& incoming, const std::string& current, int tick,
               AnswerSource& answers);

    // search, links, similarity
    void search(const std::string& raw);
    void backlinks();
    void related(const std::string& rawHops);
    void broken();
    void orphans();
    void similar(const DynArray<std::string>& words);

    // ---------- testing tools ----------
    // Runs every invariant of spec Section 5.12. False on the first break.
    bool checkInvariants(InvariantFailure& fail);

    // Small read-only questions the fuzzer asks so it only generates valid
    // commands. Names are looked up in the current folder.
    int openLineCount();                       // -1 if no document is open
    std::string openHeadName();                // "" if no document is open
    bool hasStaged(const std::string& name);   // false if there is no such document
};
