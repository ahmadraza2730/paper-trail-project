// Unit tests for links and embeds (spec Sections 5.8 and 5.9).
// Build and run from the project root with `make unit`, or by hand:
//   g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Isrc tests/unit/test_graph.cpp
//       src/graph/DocGraph.cpp src/foundation/AllocTracker.cpp -o test_graph
//   ./test_graph
//
// The documents and the explorer are not wired up yet, so these tests use a
// small stand-in, FakeDocs: each document's absolute path, whether it is
// live, its saved text and its working text. The helpers below play the part
// of save, new, rm and restore.

#include "graph/DocGraph.h"
#include "foundation/AllocTracker.h"
#include <iostream>
#include <sstream>

using namespace std;

static int passed = 0;
static int failed = 0;

static void check(bool ok, const string& what) {
    if (ok) {
        passed++;
    } else {
        failed++;
        cout << "FAIL: " << what << endl;
    }
}

static void checkText(const string& got, const string& expected, const string& what) {
    if (got == expected) {
        passed++;
        return;
    }
    failed++;
    cout << "FAIL: " << what << endl;
    cout << "--- expected ---" << endl << expected << "--- got ---" << endl << got;
}

// ---------- stand-in for documents and the path table ----------

struct FakeDoc {
    int id;
    string path;
    bool live;
    DynArray<string> saved;         // head commit text
    DynArray<string> workAuthors;   // working text
    DynArray<string> workTexts;
};

class FakeDocs;
static GraphDocuments makeView(FakeDocs* fake);

class FakeDocs {
private:
    DynArray<FakeDoc*> docs;  // FileID order
    GraphDocuments view;      // function pointers that call back into this object

public:
    FakeDocs() {
        view = makeView(this);
    }

    // lets a FakeDocs be passed wherever the graphs take a GraphDocuments
    operator const GraphDocuments&() const {
        return view;
    }
    ~FakeDocs() {
        for (int i = 0; i < docs.size(); i++) {
            delete docs.get(i);
        }
    }
    FakeDocs(const FakeDocs&) = delete;
    FakeDocs& operator=(const FakeDocs&) = delete;

    FakeDoc* byId(int file) const {
        for (int i = 0; i < docs.size(); i++) {
            if (docs.get(i)->id == file) {
                return docs.get(i);
            }
        }
        return nullptr;
    }

    FakeDoc& add(int id, const string& path) {
        FakeDoc* d = new FakeDoc();
        d->id = id;
        d->path = path;
        d->live = true;
        docs.add(d);
        return *d;
    }

    int liveCount() const {
        int n = 0;
        for (int i = 0; i < docs.size(); i++) {
            if (docs.get(i)->live) {
                n++;
            }
        }
        return n;
    }

    int liveFileId(int i) const {
        for (int d = 0; d < docs.size(); d++) {
            if (docs.get(d)->live) {
                if (i == 0) {
                    return docs.get(d)->id;
                }
                i--;
            }
        }
        return -1;
    }

    int findLive(const string& path) const {
        for (int i = 0; i < docs.size(); i++) {
            if (docs.get(i)->live && docs.get(i)->path == path) {
                return docs.get(i)->id;
            }
        }
        return -1;
    }

    string path(int file) const {
        return byId(file)->path;
    }

    int savedLineCount(int file) const {
        return byId(file)->saved.size();
    }

    string savedLine(int file, int i) const {
        return byId(file)->saved.get(i);
    }

    int workingLineCount(int file) const {
        return byId(file)->workTexts.size();
    }

    void workingLine(int file, int i, string& author, string& text) const {
        author = byId(file)->workAuthors.get(i);
        text = byId(file)->workTexts.get(i);
    }
};

// the function pointers: each casts context back to the FakeDocs
static int fakeLiveCount(void* c) { return ((FakeDocs*)c)->liveCount(); }
static int fakeLiveFileId(void* c, int i) { return ((FakeDocs*)c)->liveFileId(i); }
static int fakeFindLive(void* c, const string& p) { return ((FakeDocs*)c)->findLive(p); }
static string fakePath(void* c, int f) { return ((FakeDocs*)c)->path(f); }
static int fakeSavedLineCount(void* c, int f) { return ((FakeDocs*)c)->savedLineCount(f); }
static string fakeSavedLine(void* c, int f, int i) { return ((FakeDocs*)c)->savedLine(f, i); }
static int fakeWorkingLineCount(void* c, int f) { return ((FakeDocs*)c)->workingLineCount(f); }
static void fakeWorkingLine(void* c, int f, int i, string& a, string& t) {
    ((FakeDocs*)c)->workingLine(f, i, a, t);
}

static GraphDocuments makeView(FakeDocs* fake) {
    GraphDocuments view;
    view.context = fake;
    view.liveCountFn = fakeLiveCount;
    view.liveFileIdFn = fakeLiveFileId;
    view.findLiveFn = fakeFindLive;
    view.pathFn = fakePath;
    view.savedLineCountFn = fakeSavedLineCount;
    view.savedLineFn = fakeSavedLine;
    view.workingLineCountFn = fakeWorkingLineCount;
    view.workingLineFn = fakeWorkingLine;
    return view;
}

// ---------- helpers that play the part of the explorer and document code ----------

// new <name>: an empty document
static void newDoc(LinkGraphs& g, FakeDocs& docs, int id, const string& path) {
    docs.add(id, path);
    g.addDocument(id, docs);
}

// fork: a new document with the same saved text
static void forkDoc(LinkGraphs& g, FakeDocs& docs, int from, int id, const string& path) {
    FakeDoc& d = docs.add(id, path);
    FakeDoc* src = docs.byId(from);
    for (int i = 0; i < src->saved.size(); i++) {
        d.saved.add(src->saved.get(i));
        d.workAuthors.add(src->workAuthors.get(i));
        d.workTexts.add(src->workTexts.get(i));
    }
    g.addDocument(id, docs);
}

static void rmDoc(LinkGraphs& g, FakeDocs& docs, int id) {
    g.removeDocument(id, docs);  // while it is still at its old path
    docs.byId(id)->live = false;
}

static void restoreDoc(LinkGraphs& g, FakeDocs& docs, int id) {
    docs.byId(id)->live = true;
    g.addDocument(id, docs);
}

// saves one op, updating the fake's saved and working text if it was accepted
static bool saveOne(LinkGraphs& g, FakeDocs& docs, int id, const SavedChange& change,
                    const string& action = "save") {
    DynArray<SavedChange> changes;
    changes.add(change);
    return g.applySavedOps(id, changes, action, docs);
}

// as <author> add "text" followed by save
static bool saveAdd(LinkGraphs& g, FakeDocs& docs, int id, const string& author,
                    const string& text) {
    SavedChange change = {"", text};
    if (!saveOne(g, docs, id, change)) {
        return false;
    }
    FakeDoc* d = docs.byId(id);
    d->saved.add(text);
    d->workAuthors.add(author);
    d->workTexts.add(text);
    return true;
}

// as <author> edit <i+1> "text" followed by save
static bool saveEdit(LinkGraphs& g, FakeDocs& docs, int id, int i, const string& text) {
    FakeDoc* d = docs.byId(id);
    SavedChange change = {d->saved.get(i), text};
    if (!saveOne(g, docs, id, change)) {
        return false;
    }
    d->saved.set(i, text);
    d->workTexts.set(i, text);
    return true;
}

// as <author> delete <i+1> followed by save
static bool saveDelete(LinkGraphs& g, FakeDocs& docs, int id, int i) {
    FakeDoc* d = docs.byId(id);
    SavedChange change = {d->saved.get(i), ""};
    if (!saveOne(g, docs, id, change)) {
        return false;
    }
    for (int j = i; j + 1 < d->saved.size(); j++) {
        d->saved.set(j, d->saved.get(j + 1));
        d->workAuthors.set(j, d->workAuthors.get(j + 1));
        d->workTexts.set(j, d->workTexts.get(j + 1));
    }
    d->saved.remove();
    d->workAuthors.remove();
    d->workTexts.remove();
    return true;
}

// runs a printing call and returns what it printed
#define CAPTURE(call)                                    \
    [&]() {                                              \
        ostringstream out;                               \
        streambuf* old = cout.rdbuf(out.rdbuf());        \
        call;                                            \
        cout.rdbuf(old);                                 \
        return out.str();                                \
    }()

// a rebuilt copy must match the incrementally kept graphs
static void checkMatchesRebuild(const LinkGraphs& g, const FakeDocs& docs, const string& what) {
    LinkGraphs fresh;
    fresh.rebuild(docs);
    string why = "";
    bool same = g.sameAs(fresh, docs, why);
    check(same, what + ": graphs equal a rebuild (" + why + ")");
    check(!g.embedHasCycle(docs), what + ": embed graph has no cycle");
}

// Section 5.8 example: six documents in /food
enum { BREAKFAST = 1, RECIPES, SHOPPING, MARKET, DESSERT, NOTES, GHOST };

static void buildFood(LinkGraphs& g, FakeDocs& docs) {
    newDoc(g, docs, BREAKFAST, "/food/breakfast.txt");
    newDoc(g, docs, RECIPES, "/food/recipes.txt");
    newDoc(g, docs, SHOPPING, "/food/shopping.txt");
    newDoc(g, docs, MARKET, "/food/market.txt");
    newDoc(g, docs, DESSERT, "/food/dessert.txt");
    newDoc(g, docs, NOTES, "/food/notes.txt");
    saveAdd(g, docs, BREAKFAST, "alice", "See [[recipes.txt]].");
    saveAdd(g, docs, RECIPES, "alice", "Before: [[breakfast.txt]]");
    saveAdd(g, docs, RECIPES, "alice", "Buy at [[shopping.txt]]");
    saveAdd(g, docs, SHOPPING, "bob", "Go to [[market.txt]]");
    saveAdd(g, docs, MARKET, "bob", "Open daily.");
    saveAdd(g, docs, DESSERT, "carol", "Try [[recipes.txt]].");
    saveAdd(g, docs, NOTES, "carol", "Ask [[ghost.txt]]");
}

// ---------- markup ----------

static string joined(const DynArray<string>& list) {
    string out = "";
    for (int i = 0; i < list.size(); i++) {
        out += (i > 0 ? " " : "") + list.get(i);
    }
    return out;
}

static void testMarkup() {
    checkText(joined(linkTargets("See [[recipes.txt]] and [[/university/notes.txt]]", "/food")),
              "/food/recipes.txt /university/notes.txt", "relative and absolute links");
    checkText(joined(linkTargets("[[a.txt]] [[a.txt]]", "/")), "/a.txt /a.txt",
              "a repeated link appears twice; root folder");
    checkText(joined(linkTargets("[[my notes]] [[../x.txt]] [recipes.txt]", "/food")), "",
              "spec 3.2: space, .., single brackets are plain text");
    checkText(joined(linkTargets("[[[a.txt]]", "/food")), "/food/a.txt",
              "an extra bracket before a link");
    checkText(joined(linkTargets("[[a.txt", "/food")), "", "no closing brackets");
    checkText(joined(linkTargets("[[]] [[/]] [[/a//b]] [[/a/]]", "/food")), "",
              "empty names and empty path parts are plain text");
    checkText(joined(linkTargets("{{embed:menu.txt}}", "/food")), "",
              "an embed is not a link");
    checkText(joined(embedTargets("{{embed:menu.txt}} {{embed:/x/y.md}} {{embed: a}}", "/food")),
              "/food/menu.txt /x/y.md", "embed targets");
    checkText(joined(embedTargets("[[menu.txt]]", "/food")), "", "a link is not an embed");
    string longName(33, 'a');
    check(!validTarget(longName) && validTarget(string(32, 'a')), "names are 1 to 32 characters");
    check(!validTarget("..") && validTarget("my_notes-2.md"), "name characters");

    checkText(folderOf("/food/menu.txt"), "/food", "folder of a nested document");
    checkText(folderOf("/notes.txt"), "/", "folder of a root document");
    checkText(displayPath("/food/menu.txt", "/food"), "menu.txt", "same folder: by name");
    checkText(displayPath("/food/menu.txt", "/"), "/food/menu.txt", "other folder: full path");
    checkText(displayPath("/notes.txt", "/"), "notes.txt", "root document from the root");
}

// ---------- link graph ----------

static void testSpecLinkTranscript() {
    LinkGraphs g;
    FakeDocs docs;
    buildFood(g, docs);
    checkText(CAPTURE(g.runBacklinks(RECIPES, "/food", docs)), "breakfast.txt\ndessert.txt\n",
              "backlinks (spec 5.8)");
    checkText(CAPTURE(g.runRelated(RECIPES, "2", "/food", docs)),
              "1 breakfast.txt\n1 shopping.txt\n2 market.txt\n", "related 2 (spec 5.8)");
    checkText(CAPTURE(g.runBroken("/food", docs)), "notes.txt -> ghost.txt (link)\n",
              "broken (spec 5.8)");
    checkText(CAPTURE(g.runOrphans("/food", docs)), "dessert.txt\nnotes.txt\n",
              "orphans (spec 5.8)");
    check(g.linksOut(RECIPES) == 2 && g.backlinkCount(RECIPES) == 2, "status line counts");
    check(g.linksOut(NOTES) == 0, "an unresolved link is not an edge");
    checkMatchesRebuild(g, docs, "spec 5.8");
}

static void testRelatedHops() {
    LinkGraphs g;
    FakeDocs docs;
    buildFood(g, docs);
    checkText(CAPTURE(g.runRelated(RECIPES, "1", "/food", docs)),
              "1 breakfast.txt\n1 shopping.txt\n", "related 1 stops at distance 1");
    checkText(CAPTURE(g.runRelated(RECIPES, "0", "/food", docs)), "", "related 0 prints nothing");
    checkText(CAPTURE(g.runRelated(RECIPES, "9", "/food", docs)),
              "1 breakfast.txt\n1 shopping.txt\n2 market.txt\n",
              "related past the end; the cycle back to recipes is skipped");
    checkText(CAPTURE(g.runRelated(MARKET, "3", "/food", docs)), "", "no outgoing links");
    const char* bad[] = {"", "x", "-1", "1.5", "2a", "9999999999"};
    for (int i = 0; i < 6; i++) {
        checkText(CAPTURE(g.runRelated(RECIPES, bad[i], "/food", docs)),
                  "error: usage: related <h>\n", string("related \"") + bad[i] + "\"");
    }
}

static void testCountsAndRemoval() {
    LinkGraphs g;
    FakeDocs docs;
    buildFood(g, docs);
    // spec 5.8 "Counts and removal"
    saveEdit(g, docs, DESSERT, 0, "Try [[recipes.txt]] or [[recipes.txt]].");
    check(g.linkGraph().edgeCount(DESSERT, RECIPES) == 2, "two links in one line give count 2");
    saveEdit(g, docs, DESSERT, 0, "Try [[recipes.txt]].");
    check(g.linkGraph().edgeCount(DESSERT, RECIPES) == 1, "an edit takes the count to 1");
    checkText(CAPTURE(g.runBacklinks(RECIPES, "/food", docs)), "breakfast.txt\ndessert.txt\n",
              "the edge keeps its place in the backlinks");
    saveDelete(g, docs, DESSERT, 0);
    check(g.linkGraph().edgeCount(DESSERT, RECIPES) == 0, "deleting the line removes the edge");
    checkText(CAPTURE(g.runBacklinks(RECIPES, "/food", docs)), "breakfast.txt\n",
              "dessert.txt is no longer a backlink");
    checkMatchesRebuild(g, docs, "counts and removal");
}

static void testEditKeepsOrder() {
    LinkGraphs g;
    FakeDocs docs;
    newDoc(g, docs, 1, "/a.txt");
    newDoc(g, docs, 2, "/b.txt");
    newDoc(g, docs, 3, "/c.txt");
    saveAdd(g, docs, 1, "x", "[[b.txt]]");
    saveAdd(g, docs, 1, "x", "[[c.txt]]");
    // an edit that keeps the link to b.txt must not move it behind c.txt
    saveEdit(g, docs, 1, 0, "Now [[b.txt]] again");
    checkText(CAPTURE(g.runRelated(1, "1", "/", docs)), "1 b.txt\n1 c.txt\n",
              "outgoing edges stay in creation order");
}

static void testHealing() {
    LinkGraphs g;
    FakeDocs docs;
    buildFood(g, docs);
    newDoc(g, docs, GHOST, "/food/ghost.txt");
    checkText(CAPTURE(g.runBroken("/food", docs)), "", "new ghost.txt heals the link");
    checkText(CAPTURE(g.runBacklinks(GHOST, "/food", docs)), "notes.txt\n", "ghost backlinks");
    checkMatchesRebuild(g, docs, "after healing");

    rmDoc(g, docs, MARKET);
    checkText(CAPTURE(g.runBroken("/food", docs)), "shopping.txt -> market.txt (link)\n",
              "rm makes links to it unresolved");
    checkText(CAPTURE(g.runRelated(RECIPES, "5", "/food", docs)),
              "1 breakfast.txt\n1 shopping.txt\n", "a binned document is out of the graph");
    checkMatchesRebuild(g, docs, "after rm");

    restoreDoc(g, docs, MARKET);
    checkText(CAPTURE(g.runBroken("/food", docs)), "", "restore heals it again");
    checkText(CAPTURE(g.runBacklinks(MARKET, "/food", docs)), "shopping.txt\n",
              "market backlinks after restore");
    checkMatchesRebuild(g, docs, "after restore");
}

static void testRmRestoreOwnLinks() {
    LinkGraphs g;
    FakeDocs docs;
    buildFood(g, docs);
    // recipes links out to two documents and is linked to by two
    rmDoc(g, docs, RECIPES);
    checkText(CAPTURE(g.runBroken("/food", docs)),
              "breakfast.txt -> recipes.txt (link)\n"
              "dessert.txt -> recipes.txt (link)\n"
              "notes.txt -> ghost.txt (link)\n",
              "broken in FileID order after rm recipes");
    checkText(CAPTURE(g.runBacklinks(SHOPPING, "/food", docs)), "",
              "recipes' outgoing links are gone");
    restoreDoc(g, docs, RECIPES);
    checkText(CAPTURE(g.runRelated(RECIPES, "1", "/food", docs)),
              "1 breakfast.txt\n1 shopping.txt\n", "restore rescans its saved text");
    check(g.linkGraph().edgeCount(DESSERT, RECIPES) == 1, "backlinks come back");
    checkMatchesRebuild(g, docs, "rm and restore recipes");
}

static void testFolderRm() {
    // a folder with a.txt -> b.txt goes to the bin, c.txt outside links to both
    LinkGraphs g;
    FakeDocs docs;
    newDoc(g, docs, 1, "/box/a.txt");
    newDoc(g, docs, 2, "/box/b.txt");
    newDoc(g, docs, 3, "/c.txt");
    saveAdd(g, docs, 1, "x", "[[b.txt]]");
    saveAdd(g, docs, 3, "x", "[[/box/a.txt]] [[/box/b.txt]]");
    rmDoc(g, docs, 1);
    rmDoc(g, docs, 2);
    checkText(CAPTURE(g.runBroken("/", docs)),
              "c.txt -> /box/a.txt (link)\nc.txt -> /box/b.txt (link)\n",
              "only live documents are listed by broken");
    checkMatchesRebuild(g, docs, "folder rm");
    restoreDoc(g, docs, 2);
    restoreDoc(g, docs, 1);
    checkText(CAPTURE(g.runBroken("/", docs)), "", "folder restore heals everything");
    check(g.linkGraph().edgeCount(1, 2) == 1, "a.txt -> b.txt is back");
    // b.txt came back first, so c.txt's healed link is older than a.txt's rescan
    checkText(CAPTURE(g.runBacklinks(2, "/", docs)), "c.txt\n/box/a.txt\n",
              "other folders print the full path; backlinks in creation order");
    checkMatchesRebuild(g, docs, "folder restore");
}

static void testFork() {
    LinkGraphs g;
    FakeDocs docs;
    buildFood(g, docs);
    forkDoc(g, docs, RECIPES, 8, "/food/vegan.txt");
    checkText(CAPTURE(g.runRelated(8, "1", "/food", docs)), "1 breakfast.txt\n1 shopping.txt\n",
              "a fork gets copies of the outgoing links");
    checkText(CAPTURE(g.runBacklinks(SHOPPING, "/food", docs)), "recipes.txt\nvegan.txt\n",
              "and appears in the targets' backlinks");
    checkText(CAPTURE(g.runOrphans("/food", docs)), "dessert.txt\nnotes.txt\nvegan.txt\n",
              "a fresh fork has no backlinks");
    checkMatchesRebuild(g, docs, "fork");
}

static void testSelfLinkAndAbsolute() {
    LinkGraphs g;
    FakeDocs docs;
    newDoc(g, docs, 1, "/notes.txt");
    newDoc(g, docs, 2, "/uni/notes.txt");
    saveAdd(g, docs, 1, "x", "Me: [[notes.txt]], uni: [[/uni/notes.txt]]");
    check(g.linkGraph().edgeCount(1, 1) == 1, "a self-link is an edge");
    check(g.linkGraph().edgeCount(1, 2) == 1, "an absolute link");
    checkText(CAPTURE(g.runRelated(1, "3", "/", docs)), "1 /uni/notes.txt\n",
              "the start is never printed, even with a self-link");
    rmDoc(g, docs, 1);
    check(g.linkGraph().incoming(2).isEmpty(), "rm of a self-linking document");
    checkMatchesRebuild(g, docs, "self link");
}

// ---------- embed graph ----------

enum { MENU = 1, STARTERS, SAUCES, LUNCH };

static void buildMenu(LinkGraphs& g, FakeDocs& docs) {
    newDoc(g, docs, MENU, "/menu.txt");
    newDoc(g, docs, STARTERS, "/starters.txt");
    newDoc(g, docs, SAUCES, "/sauces.txt");
    newDoc(g, docs, LUNCH, "/lunch.txt");
    saveAdd(g, docs, MENU, "alice", "Today's menu:");
    saveAdd(g, docs, MENU, "alice", "{{embed:starters.txt}}");
    saveAdd(g, docs, MENU, "bob", "Dessert: ice cream.");
    saveAdd(g, docs, STARTERS, "bob", "Soup of the day.");
    saveAdd(g, docs, STARTERS, "bob", "{{embed:sauces.txt}}");
    saveAdd(g, docs, SAUCES, "carol", "Mint chutney.");
}

static void testSpecEmbedTranscript() {
    LinkGraphs g;
    FakeDocs docs;
    buildMenu(g, docs);
    bool ok = true;
    checkText(CAPTURE(ok = g.checkEmbed(SAUCES, "menu.txt", docs)),
              "error: embed rejected, it would create a cycle\n"
              "  menu.txt -> starters.txt -> sauces.txt -> menu.txt\n",
              "embed menu.txt from sauces.txt (spec 5.9)");
    check(!ok, "the embed is rejected");

    checkText(CAPTURE(ok = g.checkEmbed(LUNCH, "sauces.txt", docs)), "",
              "embed sauces.txt from lunch.txt prints nothing");
    check(ok, "the embed is accepted");

    // a line typed with add is checked at save time
    checkText(CAPTURE(ok = saveAdd(g, docs, SAUCES, "carol", "{{embed:menu.txt}}")),
              "error: save rejected, it would create an embed cycle\n"
              "  menu.txt -> starters.txt -> sauces.txt -> menu.txt\n",
              "save with a hand-typed cycle (spec 5.9)");
    check(!ok, "the save is rejected");
    check(g.embedGraph().outgoing(SAUCES).isEmpty(), "nothing was added");
    checkMatchesRebuild(g, docs, "rejected save");

    string shown = "";
    FakeDoc* menu = docs.byId(MENU);
    for (int i = 0; i < menu->workTexts.size(); i++) {
        shown += CAPTURE(cout << (i + 1) << " [" << menu->workAuthors.get(i) << "] "
                              << menu->workTexts.get(i) << endl;
                         g.printEmbeds(MENU, menu->workTexts.get(i), docs));
    }
    checkText(shown,
              "1 [alice] Today's menu:\n"
              "2 [alice] {{embed:starters.txt}}\n"
              "    [bob] Soup of the day.\n"
              "    [bob] {{embed:sauces.txt}}\n"
              "        [carol] Mint chutney.\n"
              "3 [bob] Dessert: ice cream.\n",
              "show expands embeds (spec 5.9)");
    check(g.linksOut(MENU) == 0 && g.backlinkCount(MENU) == 0, "embeds are not links");
}

static void testSelfEmbed() {
    LinkGraphs g;
    FakeDocs docs;
    buildMenu(g, docs);
    bool ok = true;
    checkText(CAPTURE(ok = g.checkEmbed(MENU, "menu.txt", docs)),
              "error: embed rejected, it would create a cycle\n  menu.txt -> menu.txt\n",
              "embedding a document in itself");
    check(!ok, "self embed rejected");
    checkText(CAPTURE(ok = g.checkEmbed(MENU, "bad name", docs)),
              "error: invalid name \"bad name\"\n", "embed with an invalid name");
    check(!ok, "invalid name rejected");
    checkText(CAPTURE(ok = g.checkEmbed(MENU, "later.txt", docs)), "",
              "embedding a document that does not exist yet");
    check(ok, "a missing target is allowed");
}

static void testMergeAndBatch() {
    LinkGraphs g;
    FakeDocs docs;
    buildMenu(g, docs);
    // a merge with several ops: one good link, one good embed, one cycle
    DynArray<SavedChange> changes;
    SavedChange link = {"", "See [[lunch.txt]]"};
    SavedChange fine = {"", "{{embed:lunch.txt}}"};
    SavedChange loop = {"", "{{embed:starters.txt}}"};
    changes.add(link);
    changes.add(fine);
    changes.add(loop);
    bool ok = true;
    checkText(CAPTURE(ok = g.applySavedOps(SAUCES, changes, "merge", docs)),
              "error: merge rejected, it would create an embed cycle\n"
              "  starters.txt -> sauces.txt -> starters.txt\n",
              "merge wording");
    check(!ok, "merge rejected");
    check(g.linkGraph().outgoing(SAUCES).isEmpty() && g.embedGraph().outgoing(SAUCES).isEmpty(),
          "one failure rejects the whole merge");

    changes.remove();
    check(g.applySavedOps(SAUCES, changes, "merge", docs), "without the cycle the merge passes");
    check(g.linkGraph().edgeCount(SAUCES, LUNCH) == 1 && g.embedGraph().edgeCount(SAUCES, LUNCH) == 1,
          "both edges added");
}

static void testExistingEmbedNotACycle() {
    LinkGraphs g;
    FakeDocs docs;
    buildMenu(g, docs);
    // menu already embeds starters; embedding it again is fine and counts 2
    check(saveAdd(g, docs, MENU, "alice", "{{embed:starters.txt}}"), "a second embed of the same doc");
    check(g.embedGraph().edgeCount(MENU, STARTERS) == 2, "embed count 2");
    check(g.checkEmbed(MENU, "sauces.txt", docs), "menu may embed sauces too (no path back)");
    checkMatchesRebuild(g, docs, "repeat embed");
}

static void testEmbedHealAndBroken() {
    LinkGraphs g;
    FakeDocs docs;
    newDoc(g, docs, 1, "/a.txt");
    saveAdd(g, docs, 1, "x", "{{embed:b.txt}} and [[b.txt]]");
    checkText(CAPTURE(g.runBroken("/", docs)), "a.txt -> b.txt (link)\na.txt -> b.txt (embed)\n",
              "broken lists links then embeds");
    newDoc(g, docs, 2, "/b.txt");
    check(g.embedGraph().edgeCount(1, 2) == 1 && g.linkGraph().edgeCount(1, 2) == 1,
          "new b.txt heals both");
    checkText(CAPTURE(g.runOrphans("/", docs)), "a.txt\n", "embeds do not count for orphans");
    checkMatchesRebuild(g, docs, "embed heal");
}

static void testShowSafetyNet() {
    LinkGraphs g;
    FakeDocs docs;
    buildMenu(g, docs);
    // an unsaved self-embed line in the working text of sauces
    FakeDoc* sauces = docs.byId(SAUCES);
    sauces->workAuthors.add("carol");
    sauces->workTexts.add("{{embed:menu.txt}}");
    checkText(CAPTURE(g.printEmbeds(MENU, "{{embed:starters.txt}}", docs)),
              "    [bob] Soup of the day.\n"
              "    [bob] {{embed:sauces.txt}}\n"
              "        [carol] Mint chutney.\n"
              "        [carol] {{embed:menu.txt}}\n"
              "            [embed cycle skipped]\n",
              "a document already being expanded is skipped");
    checkText(CAPTURE(g.printEmbeds(MENU, "{{embed:ghost.txt}}", docs)), "",
              "an unresolved embed shows nothing");
}

static void testShowDepthLimit() {
    LinkGraphs g;
    FakeDocs docs;
    // d1 embeds d2 embeds ... d10, each with one line of text
    for (int i = 1; i <= 10; i++) {
        newDoc(g, docs, i, "/d" + to_string(i) + ".txt");
    }
    for (int i = 10; i >= 1; i--) {
        saveAdd(g, docs, i, "x", i < 10 ? "{{embed:d" + to_string(i + 1) + ".txt}}" : "end");
    }
    string shown = CAPTURE(g.printEmbeds(1, "{{embed:d2.txt}}", docs));
    string expected = "";
    for (int level = 1; level <= 8; level++) {
        expected += string(4 * level, ' ') + "[x] {{embed:d" + to_string(level + 2) + ".txt}}\n";
    }
    checkText(shown, expected, "nesting stops after 8 levels");
    checkMatchesRebuild(g, docs, "embed chain");
}

static void testLongChainDfs() {
    // a chain of 50 embeds: the DFS is iterative, the cycle is reported in full
    LinkGraphs g;
    FakeDocs docs;
    for (int i = 1; i <= 50; i++) {
        newDoc(g, docs, i, "/c" + to_string(i) + ".txt");
    }
    for (int i = 1; i < 50; i++) {
        saveAdd(g, docs, i, "x", "{{embed:c" + to_string(i + 1) + ".txt}}");
    }
    DynArray<int> path;
    check(g.embedGraph().reaches(1, 50, path) && path.size() == 50, "DFS finds the whole chain");
    check(!g.embedGraph().reaches(50, 1, path) && path.isEmpty(), "no way back");
    bool ok = true;
    string out = CAPTURE(ok = g.checkEmbed(50, "c1.txt", docs));
    check(!ok, "closing the chain is rejected");
    check(out.find("c1.txt -> c2.txt") != string::npos &&
              out.find("c50.txt -> c1.txt\n") != string::npos,
          "the printed cycle goes all the way round");
    checkMatchesRebuild(g, docs, "long chain");
}

static void testDfsPicksFirstEdge() {
    // two ways from a back to x: the DFS follows a's first edge first
    LinkGraphs g;
    FakeDocs docs;
    newDoc(g, docs, 1, "/x.txt");
    newDoc(g, docs, 2, "/a.txt");
    newDoc(g, docs, 3, "/b.txt");
    newDoc(g, docs, 4, "/c.txt");
    saveAdd(g, docs, 2, "y", "{{embed:b.txt}} {{embed:c.txt}}");
    saveAdd(g, docs, 3, "y", "{{embed:x.txt}}");
    saveAdd(g, docs, 4, "y", "{{embed:x.txt}}");
    checkText(CAPTURE(g.checkEmbed(1, "a.txt", docs)),
              "error: embed rejected, it would create a cycle\n"
              "  a.txt -> b.txt -> x.txt -> a.txt\n",
              "DFS order is deterministic");
}

int main() {
    long long liveBefore = liveAllocations();

    testMarkup();
    testSpecLinkTranscript();
    testRelatedHops();
    testCountsAndRemoval();
    testEditKeepsOrder();
    testHealing();
    testRmRestoreOwnLinks();
    testFolderRm();
    testFork();
    testSelfLinkAndAbsolute();
    testSpecEmbedTranscript();
    testSelfEmbed();
    testMergeAndBatch();
    testExistingEmbedNotACycle();
    testEmbedHealAndBroken();
    testShowSafetyNet();
    testShowDepthLimit();
    testLongChainDfs();
    testDfsPicksFirstEdge();

    long long leaked = liveAllocations() - liveBefore;
    check(leaked == 0, "no leaked allocations");

    cout << "graph: " << passed << " passed, " << failed << " failed" << endl;
    return failed == 0 ? 0 : 1;
}
