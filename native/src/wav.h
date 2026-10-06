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
