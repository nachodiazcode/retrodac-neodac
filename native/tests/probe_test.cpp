#include "probe.h"
#include <QCoreApplication>
#include <iostream>
int main(int argc,char** argv) {
 QCoreApplication app(argc,argv); if(argc!=3) return 2;
 AudioProbe probe;
 for(int i=1;i<3;++i) {
   probe.open(QString::fromLocal8Bit(argv[i]));
   if(!probe.available() || !probe.source.contains("44100")) return 1;
   const auto signal=probe.peaks(100), eof=probe.peaks(60000);
   if(signal[0]<0.01 || signal[0]>0.2 || signal[1]<0.01 || eof[0]!=0 || eof[1]!=0) return 1;
 }
 std::cout<<"MP3/FLAC metadata, decoded signal peaks and end-of-file silence verified\n";
}
