#pragma once

#include <istream>
#include <string>
#include "foundation/DynArray.h"
#include "explorer/Explorer.h"
#include "filters/Blocklist.h"
#include "engine/Engine.h"

class Console {
private:
    bool running;
    int ticks;
    Explorer explorer;
    Blocklist blocklist;
    Engine engine;          // declared after explorer and blocklist: built after, freed before
    std::istream* input;    // where merge conflict answers come from by default
    bool echoAnswers;       // scripts echo the answer after the prompt
    AnswerSource* answerOverride;  // the fuzzer's answers, or nullptr

    // invariant checker (spec 5.12)
    bool checking;          // check on
    int checkedCount;       // commands run while checking
    bool stopped;           // a check failed: a running script stops
    std::string lastFailure;

    std::string prompt();
    bool split(const std::string& line, DynArray<std::string>& words, DynArray<bool>& quoted);
    void handle(const std::string& line);
    // handle, then (when checking) the invariant check. False if a check failed.
    bool step(const std::string& line);
    void checkCommand(const std::string& arg);
    void fuzzCommand(const std::string& rawSeed, const std::string& rawCount);
    static bool streamAnswer(void* context, std::string& answer);

public:
    Console();
    void run();
    void runScript(const std::string& fileName);

    // ---------- used by the fuzzer ----------
    // Runs one command line with the checker; answers for a merge come from
    // answers. False if an invariant broke (then failure() says which).
    bool execute(const std::string& line, AnswerSource& answers);
    void setChecking(bool on);
    int checkedCommands() const;
    const std::string& failure() const;
    Engine& engineForFuzz();

    // Called once before the program ends: `check` reports if it is still on.
    void finish();
};
