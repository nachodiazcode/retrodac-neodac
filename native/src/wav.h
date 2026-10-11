#pragma once
#include <cstdint>
#include <string>
#include <vector>
struct Wave {
    int rate = 0, channels = 0, bits = 0;
    bool floating = false;
    std::vector<char> pcm;
};
Wave readWave(const std::string& path);
// Expands packed 24-bit PCM to 32-bit (left-justified) in place, setting bits to 32.
void expandPacked24(Wave& wave);
