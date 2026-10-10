#pragma once
#include <QString>
#include <QImage>
#include <atomic>
#include <memory>
struct SpectralResult {
    QString path,codec,verdict,report,error;
    QImage spectrogram;
    double sampleRate=0,duration=0,sampledSeconds=0,cutoffHz=0,dropDb=0;
    int channels=0,bits=0,windows=0,activeWindows=0;
    bool isFlac=false,cancelled=false;
};
SpectralResult analyzeSpectrum(const QString& path,const std::shared_ptr<std::atomic_bool>& cancel={});

QRgb spectralColor(double dbfs);
