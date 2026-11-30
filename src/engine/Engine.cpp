#include "engine/Engine.h"
#include "filters/Similarity.h"
#include "foundation/Stack.h"
#include "history/Merge.h"
#include "testing/Checker.h"
#include <iostream>

using namespace std;

static const int MAX_LINES = 5000;

Engine::Engine(Explorer& explorerRef, Blocklist& blocklistRef)
    : explorer(explorerRef), blocklist(blocklistRef) {
    nextLineId = 1;
    docs.add(nullptr);  //there is no F0
    nodes.add(nullptr);

    graphDocs.context = this;
    graphDocs.liveCountFn = liveCountOf;
    graphDocs.liveFileIdFn = liveFileIdOf;
    graphDocs.findLiveFn = findLiveOf;
    graphDocs.pathFn = pathOf;
    graphDocs.savedLineCountFn = savedLineCountOf;
    graphDocs.savedLineFn = savedLineOf;
    graphDocs.workingLineCountFn = workingLineCountOf;
    graphDocs.workingLineFn = workingLineOf;

    searchDocs.context = this;
    searchDocs.liveCountFn = liveCountOf;
    searchDocs.liveFileIdFn = liveFileIdOf;
    searchDocs.headFilterFn = headFilterOf;
    searchDocs.nameFn = nameOf;
    searchDocs.workingLineFn = workingLineById;
}

Engine::~Engine() {
    //documents give their head commit back to the DAG, so they go first
    for (int i = 0; i < docs.size(); i++) {
        delete docs.get(i);
    }
}

// ---------- helpers ----------

void Engine::refreshLive() {
    DynArray<Node*> nodesNow;
    explorer.liveDocuments(nodesNow);
    live.clear();
    for (int i = 0; i < nodesNow.size(); i++) {
        live.add(nodesNow.get(i)->fileId);
    }
}

void Engine::store(int fileId, Node* node, Document* doc) {
    while (docs.size() <= fileId) {
        docs.add(nullptr);
        nodes.add(nullptr);
    }
    docs.set(fileId, doc);
    nodes.set(fileId, node);
}

Document* Engine::docOf(int fileId) const {
    if (fileId <= 0 || fileId >= docs.size()) {
        return nullptr;
    }
    return docs.get(fileId);
}

Document* Engine::openDocument(Node*& node) {
    node = explorer.openDocument();
    if (node == nullptr) {
        cout << "error: no document is open" << endl;
        return nullptr;
    }
    return docOf(node->fileId);
}

Document* Engine::findDocument(const string& name, Node*& node) {
    if (!name.empty() && name[0] == '/') {
        node = explorer.findPath(name);
    }
    else {
        node = explorer.findChild(explorer.currentFolder(), name);
    }
    if (node == nullptr) {
        cout << "error: " << name << " does not exist" << endl;
        return nullptr;
    }
    if (node->isFolder) {
        cout << "error: " << name << " is a folder, not a document" << endl;
        return nullptr;
    }
    return docOf(node->fileId);
}

bool Engine::validAuthor(const string& author) {
    bool ok = author.length() >= 1 && author.length() <= 16;
    for (int i = 0; ok && i < (int)author.length(); i++) {
        char c = author[i];
        ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    }
    if (!ok) {
        cout << "error: invalid author \"" << author << "\"" << endl;
    }
    return ok;
}

bool Engine::readLineNumber(const string& raw, int& n) {
    if (raw.empty() || raw.length() > 9) {
        return false;
    }
    n = 0;
    for (int i = 0; i < (int)raw.length(); i++) {
        if (raw[i] < '0' || raw[i] > '9') {
            return false;
        }
        n = n * 10 + (raw[i] - '0');
    }
    return true;
}

// The explorer shows lines and bytes in ls and props.
void Engine::updateNode(int fileId) {
    Node* node = nodes.get(fileId);
    Document* doc = docOf(fileId);
    node->lines = doc->lineCount();
    node->size = doc->byteSize();
}

// Adds (or removes) the postings of every saved line of a document.
void Engine::indexSavedLines(int fileId, bool add) {
    Document* doc = docOf(fileId);
    WordIndex& words = index.asWordIndex();
    int count = doc->savedLineCount();
    for (int n = 1; n <= count; n++) {
        int lineId;
        string author;
        string text;
        doc->savedLine(n, lineId, author, text);
        if (add) {
            indexInsertLine(words, fileId, lineId, text);
        }
        else {
            indexDeleteLine(words, fileId, lineId, text);
        }
    }
}

void Engine::indexOps(int fileId, const DynArray<Op>& ops) {
    WordIndex& words = index.asWordIndex();
    for (int i = 0; i < ops.size(); i++) {
        const Op& op = ops.get(i);
        if (op.type == OP_INSERT) {
            indexInsertLine(words, fileId, op.lineId, op.text);
        }
        else if (op.type == OP_DELETE) {
            indexDeleteLine(words, fileId, op.lineId, op.oldText);
        }
        else {
            indexEditLine(words, fileId, op.lineId, op.oldText, op.text);
        }
    }
}

void Engine::changesOf(const DynArray<Op>& ops, DynArray<SavedChange>& changes) {
    for (int i = 0; i < ops.size(); i++) {
        const Op& op = ops.get(i);
        SavedChange change;
        if (op.type != OP_INSERT) {
            change.oldText = op.oldText;
        }
        if (op.type != OP_DELETE) {
            change.newText = op.text;
        }
        changes.add(change);
    }
}

void Engine::printLine(int fileId, int n, bool expandEmbeds) {
    int lineId;
    string author;
    string text;
    docOf(fileId)->line(n, lineId, author, text);
    cout << n << " [" << author << "] " << text << endl;
    if (expandEmbeds) {
        graphs.printEmbeds(fileId, text, graphDocs);
    }
}

// The folder that decides whether a document is printed by name or by path.
string Engine::here() {
    return explorer.fullPath(explorer.currentFolder());
}

// ---------- adapters ----------

int Engine::liveCountOf(void* context) {
    return ((Engine*)context)->live.size();
}

int Engine::liveFileIdOf(void* context, int i) {
    return ((Engine*)context)->live.get(i);
}

int Engine::findLiveOf(void* context, const string& path) {
    Node* node = ((Engine*)context)->explorer.findPath(path);
    if (node == nullptr || node->isFolder) {
        return -1;
    }
    return node->fileId;
}

string Engine::pathOf(void* context, int file) {
    Engine* engine = (Engine*)context;
    return engine->explorer.fullPath(engine->nodes.get(file));
}

string Engine::nameOf(void* context, int file) {
    return ((Engine*)context)->nodes.get(file)->name;
}

int Engine::savedLineCountOf(void* context, int file) {
    return ((Engine*)context)->docOf(file)->savedLineCount();
}

string Engine::savedLineOf(void* context, int file, int i) {
    int lineId;
    string author;
    string text;
    ((Engine*)context)->docOf(file)->savedLine(i + 1, lineId, author, text);
    return text;
}

int Engine::workingLineCountOf(void* context, int file) {
    return ((Engine*)context)->docOf(file)->lineCount();
}

void Engine::workingLineOf(void* context, int file, int i, string& author, string& text) {
    int lineId;
    ((Engine*)context)->docOf(file)->line(i + 1, lineId, author, text);
}

const BloomFilter* Engine::headFilterOf(void* context, int file) {
    return ((Engine*)context)->docOf(file)->head()->filter;
}

bool Engine::workingLineById(void* context, int file, int line, int& number, string& author,
                             string& text) {
    Document* doc = ((Engine*)context)->docOf(file);
    number = doc->numberOf(line);
    if (number == 0) {
        return false;
    }
    int lineId;
    return doc->line(number, lineId, author, text);
}

bool Engine::commonAncestorOf(int fileA, int fileB, string& commitName, void* context) {
    Engine* engine = (Engine*)context;
    CommonAncestorResult result;
    lowestCommonAncestor(engine->stamps, engine->dag, engine->docOf(fileA)->head(),
                         engine->docOf(fileB)->head(), result);
    if (result.lca == nullptr) {
        return false;
    }
    commitName = result.lca->name();
    return true;
}

// ---------- explorer commands ----------

void Engine::newDocument(const string& name, int tick) {
    Node* node = explorer.createDocument(name, tick);
    if (node == nullptr) {
        return;
    }
    Document* doc = new Document(node->fileId, dag, nextLineId, tick);
    store(node->fileId, node, doc);
    refreshLive();
    graphs.addDocument(node->fileId, graphDocs);  //links that waited for this name now resolve
    cout << "created " << name << " (F" << node->fileId << ")" << endl;
}

void Engine::rm(const string& name) {
    Node* node = explorer.findChild(explorer.currentFolder(), name);
    if (node != nullptr) {
        //(1) a binned document must equal its saved text
        DynArray<Node*> inside;
        explorer.collectDocuments(node, inside);
        for (int i = 0; i < inside.size(); i++) {
            if (docOf(inside.get(i)->fileId)->hasChanges()) {
                cout << "error: " << inside.get(i)->name
                     << " has staged changes; save or discard first" << endl;
                return;
            }
        }
        //(2) leave the graphs while the documents are still at their old paths
        refreshLive();
        for (int i = 0; i < inside.size(); i++) {
            graphs.removeDocument(inside.get(i)->fileId, graphDocs);
        }
    }
    explorer.rm(name);
    refreshLive();
}

void Engine::restore(const string& number) {
    if (!explorer.restore(number)) {
        return;
    }
    refreshLive();
    for (int i = 0; i < live.size(); i++) {
        if (!graphs.linkGraph().hasVertex(live.get(i))) {
            graphs.addDocument(live.get(i), graphDocs);
        }
    }
}

void Engine::emptyBin() {
    DynArray<Node*> binned;
    explorer.binDocuments(binned);
    for (int i = 0; i < binned.size(); i++) {
        int file = binned.get(i)->fileId;
        indexSavedLines(file, false);  //purge its postings
        delete docs.get(file);         //gives its head commit back (may free history)
        docs.set(file, nullptr);
        nodes.set(file, nullptr);
    }
    explorer.emptyBin();
    refreshLive();
}

// ---------- editing ----------

void Engine::add(const string& author, const string& text) {
    Node* node;
    Document* doc = openDocument(node);
    if (doc == nullptr || !validAuthor(author)) {
        return;
    }
    if (doc->lineCount() >= MAX_LINES) {
        cout << "error: limit of 5000 lines per document reached" << endl;
        return;
    }
    int lineId = doc->add(author, text);
    cout << "staged InsertLine(L" << lineId << ")" << endl;
    blocklist.checkLine(doc->lineCount(), text);
    updateNode(node->fileId);
}

void Engine::insert(const string& author, const string& rawN, const string& text) {
    Node* node;
    Document* doc = openDocument(node);
    if (doc == nullptr || !validAuthor(author)) {
        return;
    }
    int n;
    int lines = doc->lineCount();
    if (!readLineNumber(rawN, n) || n < 1 || n > lines + 1) {
        cout << "error: cannot insert at line " << rawN << " (the document has " << lines
             << (lines == 1 ? " line" : " lines") << "; use 1 to " << lines + 1 << ")" << endl;
        return;
    }
    if (lines >= MAX_LINES) {
        cout << "error: limit of 5000 lines per document reached" << endl;
        return;
    }
    int lineId = doc->insert(n, author, text);
    cout << "staged InsertLine(L" << lineId << ")" << endl;
    blocklist.checkLine(n, text);
    updateNode(node->fileId);
}

void Engine::edit(const string& author, const string& rawN, const string& text) {
    Node* node;
    Document* doc = openDocument(node);
    if (doc == nullptr || !validAuthor(author)) {
        return;
    }
    int n;
    int lines = doc->lineCount();
    if (!readLineNumber(rawN, n) || n < 1 || n > lines) {
        cout << "error: line " << rawN << " does not exist (the document has " << lines
             << (lines == 1 ? " line)" : " lines)") << endl;
        return;
    }
    int lineId;
    string oldAuthor;
    string oldText;
    doc->line(n, lineId, oldAuthor, oldText);
    doc->edit(n, author, text);
    cout << "staged EditLine(L" << lineId << ")" << endl;
    blocklist.checkLine(n, text);
    updateNode(node->fileId);
}

void Engine::erase(const string& author, const string& rawN) {
    Node* node;
    Document* doc = openDocument(node);
    if (doc == nullptr || !validAuthor(author)) {
        return;
    }
    int n;
    int lines = doc->lineCount();
    if (!readLineNumber(rawN, n) || n < 1 || n > lines) {
        cout << "error: line " << rawN << " does not exist (the document has " << lines
             << (lines == 1 ? " line)" : " lines)") << endl;
        return;
    }
    int lineId;
    string oldAuthor;
    string oldText;
    doc->line(n, lineId, oldAuthor, oldText);
    doc->erase(n);
    cout << "staged DeleteLine(L" << lineId << ")" << endl;
    updateNode(node->fileId);
}

void Engine::embed(const string& author, const string& name) {
    Node* node;
    Document* doc = openDocument(node);
    if (doc == nullptr || !validAuthor(author)) {
        return;
    }
    refreshLive();
    if (!graphs.checkEmbed(node->fileId, name, graphDocs)) {
        return;  //checkEmbed printed the error and the cycle
    }
    add(author, "{{embed:" + name + "}}");
}

// ---------- reading ----------

void Engine::show() {
    Node* node;
    Document* doc = openDocument(node);
    if (doc == nullptr) {
        return;
    }
    refreshLive();
    int file = node->fileId;
    int lines = doc->lineCount();
    int blockedLines = 0;
    for (int n = 1; n <= lines; n++) {
        printLine(file, n, true);
        int lineId;
        string author;
        string text;
        doc->line(n, lineId, author, text);
        if (blocklist.lineHasBlocked(text)) {
            blockedLines++;
        }
    }
    cout << node->name << " | head " << doc->head()->name() << " | " << lines
         << (lines == 1 ? " line" : " lines") << " | staged " << doc->editCount()
         << " | links out " << graphs.linksOut(file) << " | backlinks "
         << graphs.backlinkCount(file) << " | blocked " << blockedLines << endl;
}

void Engine::authors() {
    Node* node;
    Document* doc = openDocument(node);
    if (doc == nullptr) {
        return;
    }
    DynArray<string> names;
    DynArray<int> counts;
    doc->authors(names, counts);
    for (int i = 0; i < names.size(); i++) {
        cout << names.get(i) << " " << counts.get(i) << (counts.get(i) == 1 ? " line" : " lines")
             << endl;
    }
}

void Engine::tac(const string& name) {
    Node* node;
    Document* doc = findDocument(name, node);
    if (doc == nullptr) {
        return;
    }
    for (int n = doc->lineCount(); n >= 1; n--) {
        printLine(node->fileId, n, false);
    }
}

// ---------- staging and history ----------

void Engine::save(int tick) {
    Node* node;
    Document* doc = openDocument(node);
    if (doc == nullptr) {
        return;
    }
    int file = node->fileId;
    //(1) the ops that turn the saved text into the working text
    DynArray<Op> ops;
    doc->pendingOps(ops);
    if (ops.isEmpty()) {
        doc->discard();  //edits that cancelled out: nothing is staged any more
        cout << "nothing to save" << endl;
        return;
    }
    //(2) the embed graph must stay acyclic; on a cycle the document stays staged
    DynArray<SavedChange> changes;
    changesOf(ops, changes);
    refreshLive();
    if (!graphs.applySavedOps(file, changes, "save", graphDocs)) {
        return;
    }
    //(3) commit, then the index follows the saved text
    Commit* commit = doc->commitOps(ops, tick);
    indexOps(file, ops);
    node->modified = tick;
    updateNode(file);
    cout << "saved " << commit->name() << " (" << ops.size() << (ops.size() == 1 ? " op)" : " ops)")
         << endl;
}

void Engine::discard() {
    Node* node;
    Document* doc = openDocument(node);
    if (doc == nullptr) {
        return;
    }
    int thrown = doc->discard();
    if (thrown == 0) {
        cout << "nothing to discard" << endl;
        return;
    }
    updateNode(node->fileId);
    cout << "discarded " << thrown << (thrown == 1 ? " staged op" : " staged ops") << endl;
}

void Engine::log() {
    Node* node;
    Document* doc = openDocument(node);
    if (doc != nullptr) {
        printLog(doc->head());
    }
}

void Engine::view(const string& commit) {
    Node* node;
    Document* doc = openDocument(node);
    if (doc != nullptr) {
        printView(doc->head(), commit, node->name);
    }
}

void Engine::fork(const string& sourceName, const string& newName, int tick) {
    Node* sourceNode;
    Document* source = findDocument(sourceName, sourceNode);
    if (source == nullptr) {
        return;
    }
    if (source->hasChanges()) {
        cout << "error: " << sourceNode->name << " has staged changes; save or discard first"
             << endl;
        return;
    }
    Node* node = explorer.createDocument(newName, tick);
    if (node == nullptr) {
        return;
    }
    //same saved text, same LineIDs, same head commit
    Document* doc = forkDocument(*source, node->fileId);
    store(node->fileId, node, doc);
    indexSavedLines(node->fileId, true);  //copies of the source's postings
    refreshLive();
    graphs.addDocument(node->fileId, graphDocs);
    updateNode(node->fileId);
    cout << "created " << newName << " (F" << node->fileId << ") as a fork of " << sourceNode->name
         << " at " << doc->head()->name() << endl;
}

void Engine::common(const string& a, const string& b) {
    Node* nodeA;
    Node* nodeB;
    Document* docA = findDocument(a, nodeA);
    if (docA == nullptr) {
        return;
    }
    Document* docB = findDocument(b, nodeB);
    if (docB == nullptr) {
        return;
    }
    printCommon(stamps, dag, docA->head(), nodeA->name, docB->head(), nodeB->name);
}

// Asks keep / take / abort. Returns 'k', 't' or 'a'.
static char askConflict(AnswerSource& answers) {
    bool echo = answers.echo;
    cout << "choose keep or take (or abort): ";
    while (true) {
        string answer;
        if (!answers.nextFn(answers.context, answer)) {
            cout << endl;
            return 'a';  //the input ended while a merge was waiting
        }
        int start = 0;
        int end = (int)answer.length();
        while (start < end && (answer[start] == ' ' || answer[start] == '\t')) {
            start++;
        }
        while (end > start && (answer[end - 1] == ' ' || answer[end - 1] == '\t' ||
                               answer[end - 1] == '\r')) {
            end--;
        }
        answer = answer.substr(start, end - start);
        if (echo) {
            cout << answer << endl;
        }
        if (answer == "keep") {
            return 'k';
        }
        if (answer == "take") {
            return 't';
        }
        if (answer == "abort") {
            return 'a';
        }
        cout << "choose keep, take or abort: ";
    }
}

static void printConflict(const MergeConflict& c) {
    string kind = "edit vs edit";
    if (c.incomingDeleted) {
        kind = "delete vs edit";
    }
    else if (c.currentDeleted) {
        kind = "edit vs delete";
    }
    cout << "conflict on L" << c.lineId << " (" << kind << ")" << endl;
    cout << "   current : ";
    if (c.currentDeleted) {
        cout << "(deleted)" << endl;
    }
    else {
        cout << "\"" << c.currentText << "\"" << endl;
    }
    cout << "   incoming: ";
    if (c.incomingDeleted) {
        cout << "(deleted)" << endl;
    }
    else {
        cout << "\"" << c.incomingText << "\"" << endl;
    }
}

void Engine::merge(const string& incomingName, const string& currentName, int tick,
                   AnswerSource& answers) {
    Node* inNode;
    Node* curNode;
    Document* incoming = findDocument(incomingName, inNode);
    if (incoming == nullptr) {
        return;
    }
    Document* current = findDocument(currentName, curNode);
    if (current == nullptr) {
        return;
    }
    if (inNode == curNode) {
        cout << "error: a document cannot be merged into itself" << endl;
        return;
    }
    if (current->hasChanges() || incoming->hasChanges()) {
        Node* staged = current->hasChanges() ? curNode : inNode;
        cout << "error: " << staged->name << " has staged changes; save or discard first" << endl;
        return;
    }

    //(1) Huzaima's planner works out the merge without changing anything
    MergePlan plan;
    planMerge(*incoming, *current, dag, plan);
    if (plan.status == MERGE_NO_COMMON) {
        cout << "error: " << inNode->name << " and " << curNode->name
             << " share no common ancestor" << endl;
        return;
    }
    if (plan.status == MERGE_UP_TO_DATE) {
        cout << "already up to date" << endl;
        return;
    }

    //(2) conflicts: the plan kept current's side. A "take" answer swaps in
    //    the incoming version on a copy of the result.
    DocText& ours = current->savedText();
    DocText result(ours);
    for (int i = 0; i < plan.ops.size(); i++) {
        result.apply(plan.ops.get(i));
    }
    int kept = 0;
    for (int i = 0; i < plan.conflicts.size(); i++) {
        const MergeConflict& c = plan.conflicts.get(i);
        printConflict(c);
        char answer = askConflict(answers);
        if (answer == 'a') {
            cout << "merge aborted, nothing changed" << endl;
            return;  //only the copy was touched
        }
        if (answer == 'k') {
            kept++;
            continue;
        }
        if (c.incomingDeleted) {
            result.erase(c.lineId);
        }
        else if (c.currentDeleted) {
            //put it back after the nearest line above it (in incoming) that is still here
            DocText& theirs = incoming->savedText();
            int after = 0;
            for (int n = theirs.numberOf(c.lineId) - 1; n >= 1; n--) {
                if (result.find(theirs.at(n)->lineId) != nullptr) {
                    after = theirs.at(n)->lineId;
                    break;
                }
            }
            result.insertAfter(after, c.lineId, c.incomingAuthor, c.incomingText);
        }
        else {
            result.edit(c.lineId, c.incomingAuthor, c.incomingText);
        }
    }
    if (result.lineCount() > MAX_LINES) {
        cout << "error: merge would exceed 5000 lines; nothing changed" << endl;
        return;
    }

    //(3) the ops that turn current's saved text into the result
    DynArray<Op> ops;
    diffTexts(ours, result, ops);
    DynArray<SavedChange> changes;
    changesOf(ops, changes);
    refreshLive();
    if (!graphs.applySavedOps(curNode->fileId, changes, "merge", graphDocs)) {
        return;
    }

    //(4) the merge commit: parents = (current's head, incoming's head)
    Commit* commit = current->commitOps(ops, tick, incoming->head());
    indexOps(curNode->fileId, ops);
    curNode->modified = tick;
    updateNode(curNode->fileId);
    cout << "merged " << inNode->name << " into " << curNode->name << " as " << commit->name()
         << ": " << ops.size() << " applied, 0 skipped, " << kept << " kept, 0 noted" << endl;
}

// ---------- search, links, similarity ----------

void Engine::search(const string& raw) {
    refreshLive();
    runSearch(raw, index.asWordIndex(), searchDocs);
}

void Engine::backlinks() {
    Node* node;
    if (openDocument(node) == nullptr) {
        return;
    }
    refreshLive();
    graphs.runBacklinks(node->fileId, here(), graphDocs);
}

void Engine::related(const string& rawHops) {
    Node* node;
    if (openDocument(node) == nullptr) {
        return;
    }
    refreshLive();
    graphs.runRelated(node->fileId, rawHops, here(), graphDocs);
}

void Engine::broken() {
    refreshLive();
    graphs.runBroken(here(), graphDocs);
}

void Engine::orphans() {
    refreshLive();
    graphs.runOrphans(here(), graphDocs);
}

void Engine::similar(const DynArray<string>& words) {
    int k;
    int percent;
    if (!parseSimilarArgs(words, k, percent)) {
        return;
    }
    refreshLive();
    SimilarityChecker checker;
    for (int i = 0; i < live.size(); i++) {
        int file = live.get(i);
        Document* doc = docOf(file);
        DynArray<string> lines;
        for (int n = 1; n <= doc->lineCount(); n++) {
            int lineId;
            string author;
            string text;
            doc->line(n, lineId, author, text);
            lines.add(text);
        }
        checker.addDocument(file, nodes.get(file)->name, lines);
    }
    checker.report(k, percent, commonAncestorOf, this);
}

// ---------- testing tools ----------

bool Engine::checkInvariants(InvariantFailure& fail) {
    refreshLive();
    DynArray<Commit*> heads;
    DynArray<string> owners;
    DynArray<int> files;
    DynArray<DocText*> savedTexts;

    //every document that still exists, live or in the bin
    for (int file = 1; file < docs.size(); file++) {
        Document* doc = docs.get(file);
        if (doc == nullptr) {
            continue;
        }
        string name = nodes.get(file)->name;
        //(1) both texts: AVL shape and the LineID map
        if (!checkText(doc->workingText(), name, "", fail) ||
            !checkText(doc->savedText(), name, " (saved)", fail)) {
            return false;
        }
        //(2) the saved text is what its history replays to, and its tokens are in the filter
        if (!checkHistory(dag, doc->head(), doc->savedText(), name, fail) ||
            !checkHeadFilter(doc->head(), doc->savedText(), name, fail)) {
            return false;
        }
        heads.add(doc->head());
        owners.add(name);
        files.add(file);
        savedTexts.add(&doc->savedText());
    }
    //(3) the DAG, (4) the index, (5) the graphs, (6) the blocklist
    return checkDag(dag, heads, owners, fail) && checkIndex(index, files, savedTexts, fail) &&
           checkGraphs(graphs, graphDocs, fail) && checkBlocklist(blocklist, fail);
}

int Engine::openLineCount() {
    Node* node = explorer.openDocument();
    if (node == nullptr) {
        return -1;
    }
    return docOf(node->fileId)->lineCount();
}

string Engine::openHeadName() {
    Node* node = explorer.openDocument();
    if (node == nullptr) {
        return "";
    }
    return docOf(node->fileId)->head()->name();
}

bool Engine::hasStaged(const string& name) {
    Node* node = explorer.findChild(explorer.currentFolder(), name);
    if (node == nullptr || node->isFolder) {
        return false;
    }
    return docOf(node->fileId)->hasChanges();
}
