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

struct InvariantFailure;

struct AnswerSource
{
    void* context;
    bool (*nextFn)(void* context, std::string& answer);
    bool echo;
};

class Engine
{
    private:
    Explorer* explorer;
    Blocklist* blocklist;
    CommitDag dag;
    int nextLineId;
    BPlusTree index;
    LinkGraphs graphs;
    AncestorStamps stamps;
    DynArray<Document*> docs;
    DynArray<Node*> nodes;
    DynArray<int> live;
    GraphDocuments graphDocs;
    SearchDocuments searchDocs;

    void refreshLive();
    void store(int fileId, Node* node, Document* doc);
    Document* docOf(int fileId) const;
    Document* openDocument(Node*& node);
    Document* findDocument(const std::string& name, Node*& node);
    bool validAuthor(const std::string& author);
    bool readLineNumber(const std::string& raw, int& n);
    void updateNode(int fileId);
    void indexSavedLines(int fileId, bool add);
    void indexOps(int fileId, const DynArray<Op>& ops);
    void changesOf(const DynArray<Op>& ops, DynArray<SavedChange>& changes);
    void printLine(int fileId, int n, bool expandEmbeds);
    std::string here();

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
    Engine(const Engine&)=delete;
    Engine& operator=(const Engine&)=delete;

    void newDocument(const std::string& name, int tick);
    void rm(const std::string& name);
    void restore(const std::string& number);
    void emptyBin();

    void add(const std::string& author, const std::string& text);
    void insert(const std::string& author, const std::string& rawN, const std::string& text);
    void edit(const std::string& author, const std::string& rawN, const std::string& text);
    void erase(const std::string& author, const std::string& rawN);
    void embed(const std::string& author, const std::string& name);

    void show();
    void authors();
    void tac(const std::string& name);

    void save(int tick);
    void discard();
    void log();
    void view(const std::string& commit);
    void fork(const std::string& source, const std::string& newName, int tick);
    void common(const std::string& a, const std::string& b);
    void merge(const std::string& incoming, const std::string& current, int tick,
            AnswerSource& answers);

    void search(const std::string& raw);
    void backlinks();
    void related(const std::string& rawHops);
    void broken();
    void orphans();
    void similar(const DynArray<std::string>& words);

    bool checkInvariants(InvariantFailure& fail);

    int openLineCount();
    std::string openHeadName();
    bool hasStaged(const std::string& name);
};
