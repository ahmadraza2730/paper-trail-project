#pragma once

#include <string>

class FuzzRandom
{
    private:
    unsigned long long state;

    public:
    explicit FuzzRandom(unsigned long long seed);
    unsigned long long next();
    int pick(int n);
};

void runFuzz(unsigned long long seed, int count);
