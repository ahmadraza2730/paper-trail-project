#pragma once

#include <string>
#include "foundation/DynArray.h"
#include "foundation/HashMap.h"

struct Node {
    std::string name;
    bool isFolder;
    Node* parent;
    DynArray<Node*> children;
    int fileId;
    int lines;
    int size;
    int modified;
    bool starred;
    int binNumber;
    std::string fromPath;
};

class Explorer {
private:
    Node* root;
    Node* current;
    Node* openDoc;
    Node* bin;
    HashMap<std::string, Node*> paths;
    int nextFileId;
    int documentCount;
    int nextBinNumber;
    void freeNode(Node* node);
    bool validName(const std::string& name);
    Node* addNode(const std::string& name, bool isFolder);
    void removeChild(Node* folder, Node* child);
    void removePaths(Node* node);
    int countDocuments(Node* node);
    void addPaths(Node* node);
    std::string restoredName(const std::string& name);

public:
    Explorer();
    ~Explorer();
    Node* findChild(Node* folder, const std::string& name);
    std::string fullPath(Node* node);
    bool cd(const std::string& path);
    void pwd();
    std::string breadcrumb();
    bool mkdir(const std::string& name);
    bool newFile(const std::string& name, int tick);
    bool star(const std::string& name, bool on);
    bool ls(const std::string& key, const std::string& order);
    bool props(const std::string& name);
    bool open(const std::string& name);
    bool rm(const std::string& name);
    void showBin();
    bool restore(const std::string& number);
    void emptyBin();

    // ---------- used by the engine (documents, history, search, graphs) ----------
    Node* openDocument() const;
    Node* currentFolder() const;
    // A live node by absolute path, or nullptr.
    Node* findPath(const std::string& path);
    // Like newFile but prints nothing. nullptr (after printing the error) on failure.
    Node* createDocument(const std::string& name, int tick);
    // Every document in node's subtree (node itself if it is a document).
    void collectDocuments(Node* node, DynArray<Node*>& out);
    // Live documents (not in the bin), in FileID order.
    void liveDocuments(DynArray<Node*>& out);
    // Documents in the recycle bin.
    void binDocuments(DynArray<Node*>& out);
};
