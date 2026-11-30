#pragma once

#include <string>
#include "document/DocText.h"
#include "filters/Blocklist.h"
#include "foundation/DynArray.h"
#include "graph/DocGraph.h"
#include "history/CommitDag.h"
#include "search/BPlusTree.h"

// The invariant checker (spec Section 5.12): `check on` / `check off`.
//
// An invariant is a rule that must hold after EVERY command, whatever the
// command was. If a bug breaks one, the checker catches it on the very
// command that broke it, instead of much later when some output looks odd.
//
// Each function below checks one group of rules and returns false on the
// first break, filling in the rule's name and a detail. The console prints
//     INVARIANT FAILED: <name>: <detail>
// and stops. The engine calls these with its own data (Engine::checkInvariants).
//
// Rule names:
//   avl-balance, avl-height, avl-size, avl-parent, lineid-map    document text
//   dag-parent, dag-cycle, dag-depth, dag-refcount, dag-head      commit DAG
//   saved-history     saved text = replay of the head's first-parent chain
//   bloom-false-negative   a saved token is missing from the head filter
//   bplus-tree, index-posting                                     word index
//   link-graph, embed-cycle                                       graphs
//   blocklist                                                     blocklist

struct InvariantFailure {
    std::string name;
    std::string detail;
};

// AVL shape and the LineID map of one text. which is "" for the working
// text, " (saved)" for the saved text; it is added after the document name.
bool checkText(DocText& text, const std::string& docName, const std::string& which,
               InvariantFailure& fail);

// The DAG: parents alive and older, depths, reference counts = children +
// heads, every head exists. heads may repeat (a fork shares its source's head).
bool checkDag(const CommitDag& dag, const DynArray<Commit*>& heads,
              const DynArray<std::string>& headOwners, InvariantFailure& fail);

// The saved text equals the text rebuilt by replaying the head's history.
bool checkHistory(const CommitDag& dag, Commit* head, DocText& saved, const std::string& docName,
                  InvariantFailure& fail);

// Every token of the saved text is "maybe present" in the head's filter.
bool checkHeadFilter(Commit* head, DocText& saved, const std::string& docName,
                     InvariantFailure& fail);

// B+ tree rules, then: the index holds exactly one posting (file, line) per
// distinct token of every saved line of every document, and nothing else.
bool checkIndex(const BPlusTree& index, const DynArray<int>& files,
                const DynArray<DocText*>& savedTexts, InvariantFailure& fail);

// The link and embed graphs equal graphs rebuilt from scratch from the
// saved text of every live document, and the embed graph has no cycle.
bool checkGraphs(const LinkGraphs& graphs, const GraphDocuments& docs, InvariantFailure& fail);

bool checkBlocklist(const Blocklist& blocklist, InvariantFailure& fail);
