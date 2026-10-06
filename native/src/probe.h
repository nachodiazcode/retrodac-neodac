#pragma once
#include <QString>
#include <QByteArray>
#include <array>
#include <memory>
struct AudioProbe {
    struct Impl; std::unique_ptr<Impl> impl;
    QString source="Sin archivo";
    AudioProbe(); ~AudioProbe();
    void open(const QString& path);
    std::array<float,2> peaks(qint64 milliseconds);
    static QString device(const QByteArray& uid);
    bool available() const;
};
