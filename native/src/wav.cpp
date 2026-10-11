#include "wav.h"
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <cstring>
Wave readWave(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("No se pudo abrir el archivo.");
    std::vector<unsigned char> b((std::istreambuf_iterator<char>(in)), {});
    auto u16 = [&](size_t p) -> unsigned { return b.at(p) | (unsigned(b.at(p+1)) << 8); };
    auto u32 = [&](size_t p) -> uint32_t { return u16(p) | (uint32_t(u16(p+2)) << 16); };
    auto tag = [&](size_t p, const char* s) { return p+4 <= b.size() && std::memcmp(b.data()+p,s,4)==0; };
    if (b.size()<12 || !tag(0,"RIFF") || !tag(8,"WAVE")) throw std::runtime_error("Se requiere un archivo WAV RIFF.");
    const uint64_t end = uint64_t(u32(4))+8;
    if (end>b.size() || end<12) throw std::runtime_error("WAV truncado.");
    Wave w; bool fmt=false, data=false;
    unsigned encoding=0, align=0; uint32_t byteRate=0;
    for (size_t p=12; p+8<=end;) {
        const uint32_t n=u32(p+4); const size_t start=p+8;
        if (uint64_t(start)+n>end) throw std::runtime_error("Chunk WAV truncado.");
        if (tag(p,"fmt ")) {
            if (n<16) throw std::runtime_error("Formato WAV incompleto.");
            encoding=u16(start); w.channels=u16(start+2);
            const auto rate=u32(start+4);
            if (rate>768000) throw std::runtime_error("Frecuencia no admitida.");
            w.rate=int(rate); byteRate=u32(start+8); align=u16(start+12); w.bits=u16(start+14); fmt=true;
        } else if (tag(p,"data") && !data) {
            w.pcm.assign(b.begin()+start,b.begin()+start+n); data=true;
        }
        p=start+size_t(n)+(n&1u);
    }
    w.floating=encoding==3;
    if (!fmt || !data || w.pcm.empty() || w.rate<8000 || w.channels<1 || w.channels>8 ||
        !((encoding==1 && (w.bits==16 || w.bits==24 || w.bits==32)) || (encoding==3 && w.bits==32)) ||
        align!=unsigned(w.channels*w.bits/8) || byteRate!=uint64_t(w.rate)*align || w.pcm.size()%align)
        throw std::runtime_error("WAV no admitido. Usa PCM 16/24/32 bits o float 32 bits (sin formato extensible).");
    return w;
}
void expandPacked24(Wave& wave) {
    if(wave.floating || wave.bits!=24 || wave.pcm.empty()) return;
    const size_t samples=wave.pcm.size()/3;
    std::vector<char> expanded(samples*4);
    for(size_t i=0;i<samples;++i) {
        const unsigned char* in=reinterpret_cast<const unsigned char*>(wave.pcm.data())+i*3;
        const uint32_t value=(uint32_t(in[0])<<8)|(uint32_t(in[1])<<16)|(uint32_t(in[2])<<24);
        std::memcpy(expanded.data()+i*4,&value,4);
    }
    wave.pcm.swap(expanded); wave.bits=32;
}
