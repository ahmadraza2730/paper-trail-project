#pragma once

#include <string>
#include "common/Types.h"
#include "document/DocText.h"
#include "foundation/DynArray.h"
#include "history/CommitDag.h"

// One document: its saved text, its working text and its head commit.
//
// How it fits together:
//   1. saved   = the text of the head commit. Search, links and similarity's
//                index all follow this text only.
//   2. working = saved + the staged edits. `as <author> add/insert/edit/delete`
//                change only this. show, tac and authors print it.
//   3. save    = compare saved and working line by line (by LineID), turn the
//                difference into ops, make a commit with those ops, move the
//                head to it and copy working into saved.
//   4. discard = copy saved back over working.
//
// Saving is split in two steps so the engine can check the ops first (the
// link graph rejects a save that would create an embed cycle):
//     DynArray<Op> ops;
//     doc.pendingOps(ops);              // nothing changes yet
//     if (graphs say ok) doc.commitOps(ops, tick);
// doc.save(tick) does both when there is nothing to check.
//
// The document keeps one reference on its head commit and gives it back in
// its destructor, so a Document must be destroyed before its CommitDag.
class Document {
private:
    int file;
    CommitDag* dag;
    int* nextLineId;     // the global LineID counter, owned by the engine
    Commit* headCommit;
    DocText saved;
    DocText working;
    int edits;           // edit commands since the last save or discard
    int takeLineId();
    void moveHead(Commit* commit);

public:
    // `new`: an empty document with a fresh root commit.
    Document(int fileId, CommitDag& dag, int& nextLineId, int tick);
    // `fork`: a copy of source's SAVED text with the same LineIDs, sharing
    // source's head commit. Source's staged edits are not copied.
    Document(int fileId, const Document& source);
    ~Document();
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;

    int fileId() const;
    Commit* head() const;

    // ---------- reading ----------
    // Line numbers are 1-based. Each getter returns false if there is no line n.
    int lineCount();
    bool line(int n, int& lineId, std::string& author, std::string& text);
    int savedLineCount();
    bool savedLine(int n, int& lineId, std::string& author, std::string& text);
    // Current (working) line number of a LineID, or 0 if it is not there.
    int numberOf(int lineId);
    DocText& workingText();
    DocText& savedText();
    int byteSize();  // working text: line lengths plus one newline per line

    // Distinct authors of the working lines, in order of first appearance,
    // with how many lines each wrote.
    void authors(DynArray<std::string>& names, DynArray<int>& counts);

    // ---------- edits (staged on the working text) ----------
    // add: appends a line. Returns its new LineID.
    int add(const std::string& author, const std::string& text);
    // insert: the new line becomes line n, 1 <= n <= lineCount() + 1.
    // Returns its LineID, or -1 if n is out of range.
    int insert(int n, const std::string& author, const std::string& text);
    // edit: replaces line n's text; the line's author becomes author.
    bool edit(int n, const std::string& author, const std::string& text);
    // delete line n.
    bool erase(int n);

    // ---------- save and discard ----------
    // True if working differs from saved.
    bool hasChanges();
    int editCount() const;
    // The ops a save would commit, appended to ops. Changes nothing.
    void pendingOps(DynArray<Op>& ops);
    // Commits ops (from pendingOps) and makes working the new saved text.
    // Returns the new commit. second is the incoming head for a merge, else
    // nullptr. For a merge, ops must turn saved into the merged text.
    Commit* commitOps(const DynArray<Op>& ops, int tick, Commit* second = nullptr);
    // pendingOps + commitOps. Returns nullptr (and changes nothing) if there
    // is nothing to save. The ops it committed are in head()->ops.
    Commit* save(int tick);
    // Throws away the staged edits. Returns how many edit commands that was.
    int discard();
};
