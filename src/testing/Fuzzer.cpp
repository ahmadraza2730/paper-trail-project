#include "testing/Fuzzer.h"
#include "console/Console.h"
#include "foundation/DynArray.h"
#include <fstream>
#include <iostream>
#include <sstream>

using namespace std;

// ---------- the generator ----------

FuzzRandom::FuzzRandom(unsigned long long seed) {
    state = seed % 2147483648ULL;
}

unsigned long long FuzzRandom::next() {
    state = (state * 1103515245ULL + 12345ULL) % 2147483648ULL;  // mod 2^31
    return state;
}

int FuzzRandom::pick(int n) {
    return (int)(next() % (unsigned long long)n);
}

// ---------- what the fuzzer remembers about the engine ----------
// Only what it needs to keep its commands valid. Every document lives in
// the root folder, so names are simple and unique (d1.txt, d2.txt, ...).

struct FuzzModel {
    DynArray<string> live;        // documents in the root
    DynArray<string> binned;      // documents in the recycle bin ...
    DynArray<int> binNumbers;     // ... and their bin numbers
    DynArray<string> starred;
    DynArray<string> blocked;
    DynArray<string> forkFrom;    // fork pairs, so merges can pick related documents
    DynArray<string> forkTo;
    string open;                  // the open document, "" if none
    int nextDoc = 1;
    int nextBin = 1;
    int nextFolder = 1;
    bool cdBack = false;          // the last command entered a folder
};

static const char* WORDS[] = {"eggs", "flour", "milk", "honey", "maple", "syrup", "tea",
                              "bread", "pan", "cook", "serve", "spam", "warm", "berries"};
static const int WORD_COUNT = sizeof(WORDS) / sizeof(WORDS[0]);
static const char* AUTHORS[] = {"alice", "bob", "carol", "dan"};

static int indexOf(const DynArray<string>& list, const string& value) {
    for (int i = 0; i < list.size(); i++) {
        if (list.get(i) == value) {
            return i;
        }
    }
    return -1;
}

static void removeAt(DynArray<string>& list, int i) {
    for (int j = i; j < list.size() - 1; j++) {
        list.set(j, list.get(j + 1));
    }
    list.remove();
}

static void removeAt(DynArray<int>& list, int i) {
    for (int j = i; j < list.size() - 1; j++) {
        list.set(j, list.get(j + 1));
    }
    list.remove();
}

static string anyOf(const DynArray<string>& list, FuzzRandom& rng) {
    return list.get(rng.pick(list.size()));
}

static string author(FuzzRandom& rng) {
    return AUTHORS[rng.pick(4)];
}

// A line of 1 to 6 words; now and then a link to another document.
static string lineText(FuzzModel& model, FuzzRandom& rng) {
    string text = "";
    int words = 1 + rng.pick(6);
    for (int i = 0; i < words; i++) {
        if (i > 0) {
            text += " ";
        }
        string word = WORDS[rng.pick(WORD_COUNT)];
        if (rng.pick(5) == 0) {
            word[0] = (char)(word[0] - 'a' + 'A');  //tokens are lowercased anyway
        }
        text += word;
    }
    if (!model.live.isEmpty() && rng.pick(8) == 0) {
        text += " see [[" + anyOf(model.live, rng) + "]]";
    }
    return "\"" + text + "\"";
}

// Documents with nothing staged (fork, merge and rm need that).
static void cleanDocuments(FuzzModel& model, Engine& engine, DynArray<string>& out) {
    for (int i = 0; i < model.live.size(); i++) {
        if (!engine.hasStaged(model.live.get(i))) {
            out.add(model.live.get(i));
        }
    }
}

static string newDocument(FuzzModel& model) {
    string name = "d" + to_string(model.nextDoc) + ".txt";
    model.nextDoc++;
    model.live.add(name);
    return "new " + name;
}

static string emptyBin(FuzzModel& model) {
    model.binned.clear();
    model.binNumbers.clear();
    return "emptybin";
}

static int documentTotal(FuzzModel& model) {
    return model.live.size() + model.binned.size();
}

// One valid command, chosen at random, given what the engine looks like now.
static string nextCommand(FuzzModel& model, FuzzRandom& rng, Engine& engine) {
    if (model.cdBack) {
        model.cdBack = false;
        return "cd ..";
    }
    if (model.live.isEmpty()) {
        return documentTotal(model) < 50 ? newDocument(model) : emptyBin(model);
    }
    int lines = engine.openLineCount();
    bool isOpen = model.open != "";
    int roll = rng.pick(100);

    //---------- editing the open document (about half of all commands) ----------
    if (roll >= 8 && roll < 61 && !isOpen) {
        model.open = anyOf(model.live, rng);
        return "open " + model.open;
    }
    if (roll < 8) {
        //keep the set small, so the same documents get edited, forked and
        //merged again and again (that is where conflicts come from)
        if (roll < 3 && model.live.size() < 8 && documentTotal(model) < 50) {
            return newDocument(model);
        }
        if (documentTotal(model) >= 50) {
            return emptyBin(model);
        }
        return "ls";
    }
    if (roll < 18) {
        model.open = anyOf(model.live, rng);
        return "open " + model.open;
    }
    if (roll < 38 || ((roll < 61) && lines <= 0)) {
        return "as " + author(rng) + " add " + lineText(model, rng);
    }
    if (roll < 46) {
        return "as " + author(rng) + " insert " + to_string(1 + rng.pick(lines + 1)) + " " +
               lineText(model, rng);
    }
    if (roll < 56) {
        return "as " + author(rng) + " edit " + to_string(1 + rng.pick(lines)) + " " +
               lineText(model, rng);
    }
    if (roll < 61) {
        return "as " + author(rng) + " delete " + to_string(1 + rng.pick(lines));
    }
    if (roll < 71) {
        return isOpen ? "save" : "log";
    }
    if (roll < 73) {
        return isOpen ? "discard" : "show";
    }

    //---------- history ----------
    DynArray<string> clean;
    cleanDocuments(model, engine, clean);
    if (roll < 76) {
        if (clean.isEmpty() || documentTotal(model) >= 50 || model.live.size() >= 14) {
            return "broken";
        }
        string source = anyOf(clean, rng);
        string name = "d" + to_string(model.nextDoc) + ".txt";
        model.nextDoc++;
        model.live.add(name);
        model.forkFrom.add(source);
        model.forkTo.add(name);
        return "fork " + source + " " + name;
    }
    if (roll < 80) {
        if (clean.size() < 2) {
            return "orphans";
        }
        //mostly merge a fork with its source: unrelated documents only
        //give "share no common ancestor"
        if (rng.pick(4) != 0) {
            DynArray<int> pairs;
            for (int i = 0; i < model.forkFrom.size(); i++) {
                if (indexOf(clean, model.forkFrom.get(i)) >= 0 &&
                    indexOf(clean, model.forkTo.get(i)) >= 0) {
                    pairs.add(i);
                }
            }
            if (!pairs.isEmpty()) {
                int p = pairs.get(rng.pick(pairs.size()));
                if (rng.pick(2) == 0) {
                    return "merge " + model.forkTo.get(p) + " into " + model.forkFrom.get(p);
                }
                return "merge " + model.forkFrom.get(p) + " into " + model.forkTo.get(p);
            }
        }
        int a = rng.pick(clean.size());
        int b = rng.pick(clean.size() - 1);
        if (b >= a) {
            b++;
        }
        return "merge " + clean.get(a) + " into " + clean.get(b);
    }
    if (roll < 82) {
        if (!isOpen) {
            return "backlinks";
        }
        return "as " + author(rng) + " embed " + anyOf(model.live, rng);
    }

    //---------- recycle bin ----------
    if (roll < 84) {
        if (clean.isEmpty()) {
            return "bin";
        }
        string name = anyOf(clean, rng);
        removeAt(model.live, indexOf(model.live, name));
        model.binned.add(name);
        model.binNumbers.add(model.nextBin);
        model.nextBin++;
        if (model.open == name) {
            model.open = "";
        }
        return "rm " + name;
    }
    if (roll < 85) {
        if (model.binned.isEmpty()) {
            return "bin";
        }
        int i = rng.pick(model.binned.size());
        string command = "restore " + to_string(model.binNumbers.get(i));
        model.live.add(model.binned.get(i));
        removeAt(model.binned, i);
        removeAt(model.binNumbers, i);
        return command;
    }
    if (roll < 86) {
        model.binned.clear();
        model.binNumbers.clear();
        return "emptybin";
    }

    //---------- blocklist, folders, stars ----------
    if (roll < 88) {
        string word = WORDS[rng.pick(WORD_COUNT)];
        int at = indexOf(model.blocked, word);
        if (at >= 0) {
            removeAt(model.blocked, at);
            return "unblock " + word;
        }
        model.blocked.add(word);
        return "block " + word;
    }
    if (roll < 89) {
        string name = anyOf(model.live, rng);
        int at = indexOf(model.starred, name);
        if (at >= 0) {
            removeAt(model.starred, at);
            return "unstar " + name;
        }
        model.starred.add(name);
        return "star " + name;
    }
    if (roll < 90) {
        if (rng.pick(2) == 0 || model.nextFolder == 1) {
            string name = "f" + to_string(model.nextFolder);
            model.nextFolder++;
            return "mkdir " + name;
        }
        model.open = "";
        model.cdBack = true;
        return "cd f" + to_string(1 + rng.pick(model.nextFolder - 1));
    }

    //---------- read-only queries ----------
    if (roll < 92) {
        string word = WORDS[rng.pick(WORD_COUNT)];
        if (rng.pick(3) == 0) {
            return "search " + word.substr(0, 2) + "*";
        }
        return "search " + word;
    }
    if (roll < 93) {
        return isOpen ? "show" : "ls";
    }
    if (roll < 94) {
        return isOpen ? "log" : "ls size desc";
    }
    if (roll < 95) {
        return isOpen ? "view " + engine.openHeadName() : "bin";
    }
    if (roll < 96) {
        for (int i = model.forkFrom.size() - 1; i >= 0 && rng.pick(4) != 0; i--) {
            if (indexOf(model.live, model.forkFrom.get(i)) >= 0 &&
                indexOf(model.live, model.forkTo.get(i)) >= 0) {
                return "common " + model.forkFrom.get(i) + " " + model.forkTo.get(i);
            }
        }
        return "common " + anyOf(model.live, rng) + " " + anyOf(model.live, rng);
    }
    if (roll < 97) {
        return isOpen ? "related 2" : "orphans";
    }
    if (roll < 98) {
        return "broken";
    }
    if (roll < 99) {
        return "similar 3 50";
    }
    return "tac " + anyOf(model.live, rng);
}

// ---------- merge answers ----------

struct FuzzAnswers {
    FuzzRandom* rng;
    ofstream* file;
};

// keep or take, drawn from the generator and written to the file so a
// replay reads the same answer from the next script line.
static bool fuzzAnswer(void* context, string& answer) {
    FuzzAnswers* answers = (FuzzAnswers*)context;
    answer = answers->rng->pick(2) == 0 ? "keep" : "take";
    *answers->file << answer << "\n";
    answers->file->flush();
    return true;
}

// ---------- the fuzz command ----------

void runFuzz(unsigned long long seed, int count) {
    string fileName = "fuzz_" + to_string(seed) + ".txt";
    ofstream file(fileName);
    if (!file) {
        cout << "error: cannot write " << fileName << endl;
        return;
    }

    //(1) a fresh, empty engine with the checker on
    Console* fresh = new Console();
    fresh->setChecking(true);
    FuzzRandom rng(seed);
    FuzzModel model;
    FuzzAnswers answerState;
    answerState.rng = &rng;
    answerState.file = &file;
    AnswerSource answers;
    answers.context = &answerState;
    answers.nextFn = fuzzAnswer;
    answers.echo = false;

    //(2) the commands' own output is not shown: only the summary is
    ostringstream sink;
    streambuf* screen = cout.rdbuf(sink.rdbuf());
    int ran = 0;
    bool ok = true;
    while (ran < count) {
        string command = nextCommand(model, rng, fresh->engineForFuzz());
        file << command << "\n";  //written before it runs, so a crash still leaves it
        file.flush();
        ran++;
        ok = fresh->execute(command, answers);
        sink.str("");
        if (!ok) {
            break;
        }
    }
    cout.rdbuf(screen);

    //(3) the summary
    if (ok) {
        cout << "fuzz " << seed << ": " << ran << " commands run, written to " << fileName << endl;
        cout << "invariants: all ok (checked after " << fresh->checkedCommands() << " commands)"
             << endl;
    }
    else {
        cout << fresh->failure() << endl;
        cout << "fuzz " << seed << ": stopped after " << ran << " commands, written to " << fileName
             << endl;
    }
    delete fresh;
}
