#pragma once
#include <QIODevice>
#include <QAudioFormat>
#include <QMutex>
#include <memory>
class NativeStream : public QIODevice {
    struct Impl; std::unique_ptr<Impl> impl;
    mutable QMutex mutex;
    void startWorker();
    void stopWorker();
protected:
    qint64 readData(char* data,qint64 maximum) override;
    qint64 writeData(const char*,qint64) override { return -1; }
public:
    NativeStream(); ~NativeStream() override;
    bool load(const QString& path);
    bool seekMilliseconds(qint64 position);
    QAudioFormat format() const;
    qint64 duration() const;
    bool ended() const;
    QString failure() const;
    qint64 bufferedMilliseconds() const;
    quint64 starvationCount() const;
    bool waitForReadyRead(int milliseconds) override;
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override;
};
class DeviceRateGuard {
    unsigned device=0; double previous=0,requested=0;
public:
    ~DeviceRateGuard();
    QString request(const QByteArray& uid,int rate);
    void restore();
};
class DeviceHogGuard {
    unsigned device=0;
public:
    ~DeviceHogGuard();
    QString acquire(const QByteArray& uid);
    void release();
    bool held() const { return device!=0; }
};
