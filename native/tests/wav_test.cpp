#include "wav.h"
#include <filesystem>
#include <fstream>
#include <iostream>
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
        std::filesystem::remove(path); std::cout<<"PCM metadata and truncated WAV checks passed\n";
    } catch(const std::exception& e) { std::filesystem::remove(path); std::cerr<<e.what()<<'\n'; return 1; }
}
