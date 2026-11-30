#include "history/CommitDag.h"
#include "document/DocText.h"
#include "foundation/RingQueue.h"
#include "foundation/Stack.h"
#include "foundation/Tokenizer.h"

using namespace std;

CommitDag::CommitDag() {
    byId.add(nullptr);  //there is no c0
    alive = 0;
}

CommitDag::~CommitDag() {
    //whatever is still alive goes, whatever its count
    for (int i = 0; i < byId.size(); i++) {
        if (byId.get(i) != nullptr) {
            destroy(byId.get(i));
        }
    }
}

Commit* CommitDag::make(int fileId, int tick) {
    Commit* commit = new Commit;
    commit->id = byId.size();
    commit->fileId = fileId;
    commit->tick = tick;
    commit->depth = 0;
    commit->parents[0] = nullptr;
    commit->parents[1] = nullptr;
    commit->parentCount = 0;
    commit->filter = nullptr;
    commit->lineCount = 0;
    commit->refs = 0;
    byId.add(commit);
    alive++;
    return commit;
}

void CommitDag::destroy(Commit* commit) {
    byId.set(commit->id, nullptr);
    delete commit->filter;
    delete commit;
    alive--;
}

Commit* CommitDag::createRoot(int fileId, int tick) {
    Commit* commit = make(fileId, tick);
    commit->filter = new BloomFilter();
    return commit;
}

static void addTokens(BloomFilter* filter, const string& text) {
    DynArray<string> tokens = tokenize(text);
    for (int i = 0; i < tokens.size(); i++) {
        filter->add(tokens.get(i));
    }
}

Commit* CommitDag::createCommit(Commit* first, Commit* second, const DynArray<Op>& ops,
                                int lineCount, int fileId, int tick) {
    Commit* commit = make(fileId, tick);
    commit->parents[0] = first;
    commit->parentCount = 1;
    retain(first);
    //(1) the filter starts as a copy of the parent's, so it never forgets a token
    commit->filter = new BloomFilter(*first->filter);
    if (second != nullptr) {
        commit->parents[1] = second;
        commit->parentCount = 2;
        retain(second);
        commit->filter->mergeWith(*second->filter);
    }
    //(2) then every new or changed line adds its tokens
    for (int i = 0; i < ops.size(); i++) {
        commit->ops.add(ops.get(i));
        if (ops.get(i).type != OP_DELETE) {
            addTokens(commit->filter, ops.get(i).text);
        }
    }
    commit->lineCount = lineCount;
    //(3) depth = 1 + the larger parent depth (the root has depth 0)
    commit->depth = first->depth + 1;
    if (second != nullptr && second->depth + 1 > commit->depth) {
        commit->depth = second->depth + 1;
    }
    return commit;
}

void CommitDag::retain(Commit* commit) {
    commit->refs++;
}

void CommitDag::release(Commit* commit) {
    Stack<Commit*> pending;
    pending.push(commit);
    while (!pending.isEmpty()) {
        Commit* current = pending.pop();
        current->refs--;
        if (current->refs > 0) {
            continue;
        }
        for (int i = 0; i < current->parentCount; i++) {
            pending.push(current->parents[i]);
        }
        destroy(current);
    }
}

Commit* CommitDag::find(int id) const {
    if (id <= 0 || id >= byId.size()) {
        return nullptr;
    }
    return byId.get(id);
}

Commit* CommitDag::findByName(const string& name) const {
    int start = 0;
    if (!name.empty() && (name[0] == 'c' || name[0] == 'C')) {
        start = 1;
    }
    if (start >= (int)name.length() || name.length() - start > 9) {
        return nullptr;
    }
    int id = 0;
    for (int i = start; i < (int)name.length(); i++) {
        if (name[i] < '0' || name[i] > '9') {
            return nullptr;
        }
        id = id * 10 + (name[i] - '0');
    }
    return find(id);
}

int CommitDag::idLimit() const {
    return byId.size();
}

int CommitDag::liveCount() const {
    return alive;
}

void CommitDag::materialize(Commit* commit, DocText& out) const {
    //walk up the first parents to the root, then replay root -> commit
    DynArray<Commit*> chain;
    Commit* current = commit;
    while (current != nullptr) {
        chain.add(current);
        current = current->parents[0];
    }
    out.clear();
    for (int i = chain.size() - 1; i >= 0; i--) {
        const DynArray<Op>& ops = chain.get(i)->ops;
        for (int j = 0; j < ops.size(); j++) {
            out.apply(ops.get(j));
        }
    }
}

void CommitDag::markAncestors(Commit* commit, DynArray<bool>& marks) const {
    marks.clear();
    for (int i = 0; i < byId.size(); i++) {
        marks.add(false);
    }
    RingQueue<Commit*> queue;
    marks.set(commit->id, true);
    queue.add(commit);
    while (!queue.isEmpty()) {
        Commit* current = queue.remove();
        for (int i = 0; i < current->parentCount; i++) {
            Commit* parent = current->parents[i];
            if (!marks.get(parent->id)) {
                marks.set(parent->id, true);
                queue.add(parent);
            }
        }
    }
}

bool CommitDag::isAncestor(Commit* ancestor, Commit* commit) const {
    DynArray<bool> marks;
    markAncestors(commit, marks);
    return marks.get(ancestor->id);
}
