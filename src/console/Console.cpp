#include "console/Console.h"
#include "filters/BloomFilter.h"
#include "testing/Checker.h"
#include "testing/Fuzzer.h"
#include <iostream>
#include <fstream>
#include <cstdlib>

using namespace std;

struct CommandInfo {
    const char* name;
    int minArgs;
    int maxArgs;
    const char* usage;
};

static const CommandInfo commands[] = {
    {"pwd", 0, 0, "pwd"},
    {"cd", 1, 1, "cd <path>"},
    {"ls", 0, 2, "ls [name|modified|size|ext] [asc|desc]"},
    {"mkdir", 1, 1, "mkdir <name>"},
    {"new", 1, 1, "new <name>"},
    {"open", 1, 1, "open <name>"},
    {"star", 1, 1, "star <name>"},
    {"unstar", 1, 1, "unstar <name>"},
    {"props", 1, 1, "props <name>"},
    {"rm", 1, 1, "rm <name>"},
    {"bin", 0, 0, "bin"},
    {"restore", 1, 1, "restore <n>"},
    {"emptybin", 0, 0, "emptybin"},
    {"show", 0, 0, "show"},
    {"authors", 0, 0, "authors"},
    {"tac", 1, 1, "tac <name>"},
    {"save", 0, 0, "save"},
    {"discard", 0, 0, "discard"},
    {"log", 0, 0, "log"},
    {"view", 1, 1, "view <commit>"},
    {"fork", 2, 2, "fork <doc> <new-name>"},
    {"common", 2, 2, "common <doc1> <doc2>"},
    {"merge", 3, 3, "merge <incoming> into <current>"},
    {"search", 1, 1, "search <word>"},
    {"backlinks", 0, 0, "backlinks"},
    {"related", 1, 1, "related <h>"},
    {"broken", 0, 0, "broken"},
    {"orphans", 0, 0, "orphans"},
    {"similar", 1, 2, "similar <k> [percent]"},
    {"block", 1, 1, "block <word>"},
    {"unblock", 1, 1, "unblock <word>"},
    {"blocked", 0, 0, "blocked"},
    {"fptest", 4, 4, "fptest <bloom|counting> <m> <k> <n>"},
    {"check", 1, 1, "check on|off"},
    {"fuzz", 2, 2, "fuzz <seed> <count>"},
    {"run", 1, 1, "run <file>"},
    {"exit", 0, 0, "exit"}
};

static const CommandInfo asCommands[] = {
    {"add", 1, 1, "as <author> add \"text\""},
    {"insert", 2, 2, "as <author> insert <n> \"text\""},
    {"edit", 2, 2, "as <author> edit <n> \"text\""},
    {"delete", 1, 1, "as <author> delete <n>"},
    {"embed", 1, 1, "as <author> embed <name>"}
};

static const int commandCount = sizeof(commands) / sizeof(commands[0]);
static const int asCommandCount = sizeof(asCommands) / sizeof(asCommands[0]);

static int findCommand(const CommandInfo table[], int size, const string& name) {
    for (int i = 0; i < size; i++) {
        if (name == table[i].name) {
            return i;
        }
    }
    return -1;
}

static bool checkUsage(DynArray<string>& words, DynArray<bool>& quoted) {
    string command = words.get(0);
    if (command == "as") {
        if (words.size() < 3) {
            cout << "error: usage: as <author> <command>" << endl;
            return false;
        }

        //getting the action from asCommands
        string action = words.get(2);
        int index = findCommand(asCommands, asCommandCount, action);
        if (index == -1) {
            cout << "error: unknown command \"" << action << "\"" << endl;
            return false;
        }

        //counts the words and compares with min and max number of arguments
        int args = words.size() - 3;
        if (args < asCommands[index].minArgs || args > asCommands[index].maxArgs) {
            cout << "error: usage: " << asCommands[index].usage << endl;
            return false;
        }

        //for add, insert and edit the word needs to be quoted
        if ((action == "add" || action == "insert" || action == "edit") && !quoted.get(words.size() - 1)) {
            cout << "error: text must be inside double quotes" << endl;
            return false;
        }
        return true;
    }
    //same for commands
    int index = findCommand(commands, commandCount, command);
    if (index == -1) {
        cout << "error: unknown command \"" << command << "\"" << endl;
        return false;
    }
    int args = words.size() - 1;
    if (args < commands[index].minArgs || args > commands[index].maxArgs) {
        cout << "error: usage: " << commands[index].usage << endl;
        return false;
    }
    //merge has a fixed word in middle that is into
    if (command == "merge" && words.get(2) != "into") {
        cout << "error: usage: " << commands[index].usage << endl;
        return false;
    }
    return true;
}

static bool isBlank(const string& line) {
    for (int i = 0; i < (int)line.length(); i++) {
        if (line[i] != ' ' && line[i] != '\t') {
            return false;
        }
    }
    return true;
}

Console::Console() : engine(explorer, blocklist) {
    running = true;
    ticks = 0;
    input = &cin;
    echoAnswers = false;
    answerOverride = nullptr;
    checking = false;
    checkedCount = 0;
    stopped = false;
}

// Merge answers from the console's current input (keyboard or script).
bool Console::streamAnswer(void* context, string& answer) {
    Console* console = (Console*)context;
    if (!getline(*console->input, answer)) {
        return false;
    }
    if (!answer.empty() && answer[answer.length() - 1] == '\r') {
        answer.erase(answer.length() - 1);
    }
    return true;
}

// ---------- the invariant checker ----------

bool Console::step(const string& line) {
    handle(line);
    if (!checking || isBlank(line)) {
        return true;
    }
    //`check on` and `check off` themselves are not counted
    DynArray<string> words;
    DynArray<bool> quoted;
    if (split(line, words, quoted) && !words.isEmpty() && words.get(0) == "check") {
        return true;
    }
    checkedCount++;
    InvariantFailure fail;
    if (engine.checkInvariants(fail)) {
        return true;
    }
    lastFailure = "INVARIANT FAILED: " + fail.name + ": " + fail.detail;
    cout << lastFailure << endl;
    checking = false;
    stopped = true;  //a running script stops here
    return false;
}

void Console::checkCommand(const string& arg) {
    if (arg == "on") {
        checking = true;
        checkedCount = 0;
        stopped = false;
    }
    else if (arg == "off") {
        if (checking) {
            cout << "invariants: all ok (checked after " << checkedCount << " commands)" << endl;
        }
        checking = false;
    }
    else {
        cout << "error: usage: check on|off" << endl;
    }
}

void Console::finish() {
    if (checking) {
        cout << "invariants: all ok (checked after " << checkedCount << " commands)" << endl;
        checking = false;
    }
}

bool Console::execute(const string& line, AnswerSource& answers) {
    answerOverride = &answers;
    bool ok = step(line);
    answerOverride = nullptr;
    return ok;
}

void Console::setChecking(bool on) {
    checking = on;
    checkedCount = 0;
}

int Console::checkedCommands() const {
    return checkedCount;
}

const string& Console::failure() const {
    return lastFailure;
}

Engine& Console::engineForFuzz() {
    return engine;
}

void Console::fuzzCommand(const string& rawSeed, const string& rawCount) {
    long long seed = 0;
    long long count = 0;
    bool ok = !rawSeed.empty() && !rawCount.empty() && rawSeed.length() <= 10 &&
              rawCount.length() <= 7;
    for (int i = 0; ok && i < (int)rawSeed.length(); i++) {
        ok = rawSeed[i] >= '0' && rawSeed[i] <= '9';
        seed = seed * 10 + (rawSeed[i] - '0');
    }
    for (int i = 0; ok && i < (int)rawCount.length(); i++) {
        ok = rawCount[i] >= '0' && rawCount[i] <= '9';
        count = count * 10 + (rawCount[i] - '0');
    }
    if (!ok || count < 1) {
        cout << "error: usage: fuzz <seed> <count>" << endl;
        return;
    }
    runFuzz((unsigned long long)seed, (int)count);
}

string Console::prompt() {
    return explorer.breadcrumb() + " $ ";
}

bool Console::split(const string& line, DynArray<string>& words, DynArray<bool>& quoted) {
    int i = 0;
    int n = (int)line.length();
    while (i < n) {
        if (line[i] == ' ' || line[i] == '\t') {
            i++;
        }
        else if (line[i] == '"') {
            string text = "";
            bool closed = false;
            i++;
            while (i < n) {
                if (line[i] == '\\' && i + 1 < n && line[i + 1] == '"') {
                    text += '"';
                    i += 2;
                }
                else if (line[i] == '"') {
                    closed = true;
                    i++;
                    break;
                }
                else {
                    text += line[i];
                    i++;
                }
            }
            if (!closed) {
                cout << "error: text must be inside double quotes" << endl;
                return false;
            }
            if ((int)text.length() > 200) {
                cout << "error: line text is longer than 200 characters" << endl;
                return false;
            }
            words.add(text);
            quoted.add(true);
        }
        else {
            string word = "";
            while (i < n && line[i] != ' ' && line[i] != '\t') {
                word += line[i];
                i++;
            }
            words.add(word);
            quoted.add(false);
        }
    }
    return true;
}

void Console::handle(const string& line) {
    if (isBlank(line)) {
        return;
    }
    ticks++;
    DynArray<string> words;
    DynArray<bool> quoted;
    if (!split(line, words, quoted)) {
        return;
    }
    if (words.isEmpty()) {
        return;
    }
    if (!checkUsage(words, quoted)) {
        return;
    }
    string command = words.get(0);
    if (command == "exit") {
        running = false;
    }
    else if (command == "run") {
        runScript(words.get(1));
    }
    else if (command == "cd") {
        explorer.cd(words.get(1));
    }
    else if (command == "pwd") {
        explorer.pwd();
    }
    else if (command == "mkdir") {
        explorer.mkdir(words.get(1));
    }
    else if (command == "new") {
        engine.newDocument(words.get(1), ticks);
    }
    else if (command == "star") {
        explorer.star(words.get(1), true);
    }
    else if (command == "unstar") {
        explorer.star(words.get(1), false);
    }
    else if (command == "ls") {
        string key = "name";
        string order = "asc";
        if (words.size() > 1) {
            key = words.get(1);
        }
        if (words.size() > 2) {
            order = words.get(2);
        }
        explorer.ls(key, order);
    }
    else if (command == "props") {
        explorer.props(words.get(1));
    }
    else if (command == "open") {
        explorer.open(words.get(1));
    }
    else if (command == "rm") {
        engine.rm(words.get(1));
    }
    else if (command == "bin") {
        explorer.showBin();
    }
    else if (command == "restore") {
        engine.restore(words.get(1));
    }
    else if (command == "emptybin") {
        engine.emptyBin();
    }
    //---------- editing: as <author> <action> ... ----------
    else if (command == "as") {
        string author = words.get(1);
        string action = words.get(2);
        if (action == "add") {
            engine.add(author, words.get(3));
        }
        else if (action == "insert") {
            engine.insert(author, words.get(3), words.get(4));
        }
        else if (action == "edit") {
            engine.edit(author, words.get(3), words.get(4));
        }
        else if (action == "delete") {
            engine.erase(author, words.get(3));
        }
        else {
            engine.embed(author, words.get(3));
        }
    }
    //---------- reading ----------
    else if (command == "show") {
        engine.show();
    }
    else if (command == "authors") {
        engine.authors();
    }
    else if (command == "tac") {
        engine.tac(words.get(1));
    }
    //---------- staging and history ----------
    else if (command == "save") {
        engine.save(ticks);
    }
    else if (command == "discard") {
        engine.discard();
    }
    else if (command == "log") {
        engine.log();
    }
    else if (command == "view") {
        engine.view(words.get(1));
    }
    else if (command == "fork") {
        engine.fork(words.get(1), words.get(2), ticks);
    }
    else if (command == "common") {
        engine.common(words.get(1), words.get(2));
    }
    else if (command == "merge") {
        AnswerSource fromInput;
        fromInput.context = this;
        fromInput.nextFn = streamAnswer;
        fromInput.echo = echoAnswers;
        engine.merge(words.get(1), words.get(3), ticks,
                     answerOverride != nullptr ? *answerOverride : fromInput);
    }
    //---------- search, links, similarity ----------
    else if (command == "search") {
        engine.search(words.get(1));
    }
    else if (command == "backlinks") {
        engine.backlinks();
    }
    else if (command == "related") {
        engine.related(words.get(1));
    }
    else if (command == "broken") {
        engine.broken();
    }
    else if (command == "orphans") {
        engine.orphans();
    }
    else if (command == "similar") {
        engine.similar(words);
    }
    //---------- testing tools ----------
    else if (command == "check") {
        checkCommand(words.get(1));
    }
    else if (command == "fuzz") {
        fuzzCommand(words.get(1), words.get(2));
    }
    else if (command == "block") {
        blocklist.block(words.get(1));
    }
    else if (command == "unblock") {
        blocklist.unblock(words.get(1));
    }
    else if (command == "blocked") {
        blocklist.printBlocked();
    }
    else if (command == "fptest") {
        string type = words.get(1);
        int m = atoi(words.get(2).c_str());
        int k = atoi(words.get(3).c_str());
        int n = atoi(words.get(4).c_str());
        if ((type != "bloom" && type != "counting") || m <= 0 || k <= 0 || n < 0) {
            cout << "error: usage: fptest <bloom|counting> <m> <k> <n>" << endl;
        }
        else if (type == "bloom") {
            fpTestBloom(m, k, n);
        }
        else {
            Blocklist test(m, k);
            test.runFpTest(n);
        }
    }
}

void Console::run() {
    string line;
    while (running) {
        cout << prompt();
        if (!getline(cin, line)) {
            cout << endl;
            break;
        }
        stopped = false;
        step(line);
    }
}

void Console::runScript(const string& fileName) {
    ifstream file(fileName);
    if (!file) {
        cout << "error: cannot open " << fileName << endl;
        return;
    }
    //merge answers come from the next lines of this script while it runs
    istream* oldInput = input;
    bool oldEcho = echoAnswers;
    input = &file;
    echoAnswers = true;
    string line;
    while (running && !stopped && getline(file, line)) {
        if (!line.empty() && line[line.length() - 1] == '\r') {
            line.erase(line.length() - 1);  //scripts saved on Windows end lines with \r\n
        }
        if (isBlank(line) || line[0] == '#') {
            continue;
        }
        cout << prompt() << line << endl;
        step(line);
    }
    input = oldInput;
    echoAnswers = oldEcho;
}
