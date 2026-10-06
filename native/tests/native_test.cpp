#include "native_stream.h"
#include "wav.h"
#include <QCoreApplication>
#include <QMediaDevices>
#include <QDebug>
#include <cstring>
#include <cmath>
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv); if(argc!=4) return 2;
    const auto reference=readWave(argv[1]);
    if(reference.bits!=16 || reference.floating) return 2;
    for(int i=1;i<4;++i) {
        NativeStream stream;
        if(!stream.load(QString::fromLocal8Bit(argv[i]))) { qCritical()<<stream.failure(); return 1; }
        if(stream.format().sampleRate()!=reference.rate || stream.format().channelCount()!=reference.channels) return 1;
        QByteArray decoded; while(!stream.ended()) { const auto block=stream.read(4096); if(block.isEmpty() && !stream.ended()) { if(!stream.waitForReadyRead(2000) && !stream.ended()) return 1; continue; } decoded+=block; }
        if(!stream.failure().isEmpty() || decoded.isEmpty()) return 1;
        if(i<3) {
            if(decoded.size()!=qsizetype(reference.pcm.size()*2)) return 1;
            for(size_t n=0;n<reference.pcm.size()/2;++n) {
                int16_t input=0; float output=0; std::memcpy(&input,reference.pcm.data()+n*2,2); std::memcpy(&output,decoded.constData()+n*4,4);
                if(output!=float(input)/32768.f) { qCritical()<<"Sample mismatch"<<i<<n; return 1; }
            }
        }
        if(!stream.seekMilliseconds(0) || stream.ended() || stream.read(4096)!=decoded.left(4096)) return 1;
        for(const int position:{500,250,750,0,500}) {
            if(!stream.seekMilliseconds(position)) return 1;
            auto block=stream.read(4096);
            if(block.isEmpty() && stream.waitForReadyRead(2000)) block=stream.read(4096);
            if(block.isEmpty()) return 1;
            if(i<3) {
                const auto offset=qint64(position)*reference.rate/1000*reference.channels*4;
                if(block!=decoded.mid(offset,block.size())) { qCritical()<<"Buffered seek mismatch"<<position; return 1; }
            }
        }
    }
    qInfo()<<"PCM16 WAV/FLAC samples preserved exactly as float; ring refill, MP3 streaming and repeated seeks verified";
    return 0;
}
