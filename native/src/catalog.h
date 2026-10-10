#pragma once
#include <QString>
#include <QImage>
#include <QColor>
struct TrackInfo {
    QString title,artist,album,albumArtist,composer,coverSource;
    QImage cover;
    bool albumFromFolder=false;
    QString albumKey() const { return albumArtist+QChar(0x1f)+album; }
    QString searchable() const { return title+" "+artist+" "+album+" "+albumArtist+" "+composer; }
};
TrackInfo readTrackInfo(const QString& path,bool artwork=true,int edge=512);
QColor coverAccent(const QImage& image);
