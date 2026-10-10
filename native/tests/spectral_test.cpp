#include "spectral.h"
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QCryptographicHash>
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);
    if(argc<2)return 2;
    QFile source(QString::fromLocal8Bit(argv[1])); if(!source.open(QIODevice::ReadOnly))return 2;
    const auto before=QCryptographicHash::hash(source.readAll(),QCryptographicHash::Sha256);source.close();
    const auto r=analyzeSpectrum(QString::fromLocal8Bit(argv[1]));
    if(!r.error.isEmpty()){qCritical().noquote()<<r.error;return 1;}
    qInfo().noquote()<<r.report;
    if(argc>2) {
        const QString expected=QString::fromLocal8Bit(argv[2]);
        if(expected=="cut" && !(r.isFlac && r.cutoffHz>=12000 && r.cutoffHz<=20500))return 3;
        if(expected=="broad" && !(r.isFlac && r.cutoffHz==0 && r.verdict=="Sin corte espectral marcado detectado"))return 4;
        if(expected=="uncertain" && (r.cutoffHz!=0 || r.verdict!="Análisis no concluyente"))return 5;
        if(expected=="lossy" && (r.isFlac || r.verdict!="Formato con pérdida detectado"))return 6;
    }
    if(r.spectrogram.isNull() || r.windows<1 || r.windows>160)return 7;
    auto flag=std::make_shared<std::atomic_bool>(true);if(!analyzeSpectrum(r.path,flag).cancelled)return 8;
    if(analyzeSpectrum("/missing/audio.flac").error.isEmpty())return 9;
    if(!source.open(QIODevice::ReadOnly) || before!=QCryptographicHash::hash(source.readAll(),QCryptographicHash::Sha256))return 10;
    return 0;
}
