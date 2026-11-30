#pragma once

#include <string>

// The seeded fuzzer (spec Section 5.12): `fuzz <seed> <count>`.
//
// A fuzzer is a robot user. It types `count` random but valid commands into
// a brand-new, empty PaperTrail, with the invariant checker on after every
// one. If any command breaks a rule, the run stops right there and prints
// INVARIANT FAILED.
//
// "Seeded" means the randomness is fake but repeatable: every random number
// comes from
//     state = (state * 1103515245 + 12345) mod 2^31
// starting at state = seed. The same seed always produces the same numbers,
// so the same commands, so the same run. Every command is also written to
// fuzz_<seed>.txt as it is made (merge answers included), so
// `papertrail fuzz_<seed>.txt` replays a failing run exactly, ending with
// the command that broke the rule.

// The generator: one step of the spec's linear congruential generator.
class FuzzRandom {
private:
    unsigned long long state;

public:
    explicit FuzzRandom(unsigned long long seed);
    // The next raw number, 0 to 2^31 - 1.
    unsigned long long next();
    // A number from 0 to n - 1.
    int pick(int n);
};

// Runs the fuzz command and prints its summary.
void runFuzz(unsigned long long seed, int count);
