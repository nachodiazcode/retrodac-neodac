#include "wav.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <cstring>
#include <stdexcept>
int main() {
    auto path=std::filesystem::temp_directory_path()/"retrodac-parser-test.wav";
    auto write=[&](bool truncated) {
        std::ofstream f(path,std::ios::binary);
        auto n=[&](unsigned v,int count){ for(int i=0;i<count;++i) f.put(char((v>>(i*8))&255)); };
        f.write("RIFF",4); n(40,4); f.write("WAVEfmt ",8); n(16,4); n(1,2); n(2,2); n(48000,4); n(192000,4); n(4,2); n(16,2); f.write("data",4); n(4,4); if(!truncated) n(0,4);
    };
    try {
        write(false); auto w=readWave(path.string());
        if(w.rate!=48000 || w.channels!=2 || w.bits!=16 || w.pcm.size()!=4) throw std::runtime_error("PCM metadata mismatch");
        write(true); bool rejected=false; try { readWave(path.string()); } catch(const std::exception&) { rejected=true; }
        if(!rejected) throw std::runtime_error("Truncated WAV accepted");
        auto write24=[&]() {
            std::ofstream f(path,std::ios::binary);
            auto n=[&](unsigned v,int count){ for(int i=0;i<count;++i) f.put(char((v>>(i*8))&255)); };
            f.write("RIFF",4); n(39,4); f.write("WAVEfmt ",8); n(16,4); n(1,2); n(1,2); n(96000,4); n(288000,4); n(3,2); n(24,2); f.write("data",4); n(3,4); f.put(char(0x00)); f.put(char(0x00)); f.put(char(0x80));
        };
        write24(); auto w24=readWave(path.string());
        if(w24.bits!=24 || w24.channels!=1 || w24.pcm.size()!=3) throw std::runtime_error("24-bit PCM metadata mismatch");
        expandPacked24(w24);
        if(w24.bits!=32 || w24.pcm.size()!=4) throw std::runtime_error("24-bit expansion failed");
        int32_t expanded=0; std::memcpy(&expanded,w24.pcm.data(),4);
        if(expanded!=int32_t(0x80000000u)) throw std::runtime_error("24-bit expansion value mismatch");
        std::filesystem::remove(path); std::cout<<"PCM metadata, truncated WAV and 24-bit expansion checks passed\n";
    } catch(const std::exception& e) { std::filesystem::remove(path); std::cerr<<e.what()<<'\n'; return 1; }
}
