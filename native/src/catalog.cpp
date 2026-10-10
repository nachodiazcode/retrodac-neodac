#include "catalog.h"
#include <fileref.h>
#include <tag.h>
#include <tpropertymap.h>
#include <tvariant.h>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QRegularExpression>
#include <QBuffer>
#include <QImageReader>
#include <array>
#include <algorithm>
static QString text(const TagLib::String& value) { return QString::fromUtf8(value.toCString(true)).trimmed(); }
static QImage decodeCover(QByteArray bytes,int edge) {
    if(bytes.isEmpty() || bytes.size()>32*1024*1024) return {};
    QBuffer buffer(&bytes); buffer.open(QIODevice::ReadOnly); QImageReader reader(&buffer);
    reader.setAutoTransform(true); const QSize size=reader.size();
    if(!size.isValid() || size.width()>16384 || size.height()>16384) return {};
    reader.setScaledSize(size.scaled(edge,edge,Qt::KeepAspectRatio)); return reader.read();
}
TrackInfo readTrackInfo(const QString& path,bool artwork,int edge) {
    TrackInfo result; result.title=QFileInfo(path).completeBaseName();
    if(!QFileInfo(path).isFile()) return result;
    const auto bytes=QFile::encodeName(path);
#ifdef Q_OS_WIN
    TagLib::FileRef ref(reinterpret_cast<const wchar_t*>(path.utf16()),false);
#else
    TagLib::FileRef ref(bytes.constData(),false);
#endif
    if(!ref.isNull() && ref.tag()) {
        auto* tag=ref.tag(); const QString title=text(tag->title()); if(!title.isEmpty()) result.title=title;
        result.artist=text(tag->artist()); result.album=text(tag->album());
        const auto props=ref.properties();
        auto property=[&](const char* key) { QStringList values; if(props.contains(key)) for(const auto& value:props[key]) values.append(text(value)); return values.join(" / "); };
        result.albumArtist=property("ALBUMARTIST"); result.composer=property("COMPOSER");
        if(artwork) {
            const auto pictures=ref.complexProperties("PICTURE");
            for(const auto& picture:pictures) {
                if(!picture.contains("data")) continue;
                const auto data=picture["data"].toByteVector();
                if(data.size()>32*1024*1024) continue;
                auto image=decodeCover(QByteArray(data.data(),int(data.size())),edge);
                if(image.isNull()) continue;
                const bool front=picture.contains("pictureType") && text(picture["pictureType"].toString())=="Front Cover";
                if(result.cover.isNull() || front) { result.cover=image; result.coverSource="Carátula integrada"; }
                if(front) break;
            }
        }
    }
    const QDir trackDir=QFileInfo(path).absoluteDir(); QDir albumDir=trackDir;
    const QRegularExpression discPattern("^(?:cd|disc|disk|disco)[ _-]*[0-9]+$",QRegularExpression::CaseInsensitiveOption);
    const bool discFolder=discPattern.match(trackDir.dirName()).hasMatch(); if(discFolder) albumDir.cdUp();
    if(result.album.isEmpty()) { result.album=albumDir.dirName(); result.albumFromFolder=!result.album.isEmpty(); }
    if(result.albumArtist.isEmpty()) result.albumArtist=result.artist;
    if(artwork && result.cover.isNull()) {
        QList<QDir> directories{trackDir}; if(discFolder) directories.append(albumDir);
        for(const auto& dir:directories) {
        for(const auto& name:{"cover.jpg","cover.png","folder.jpg","folder.png","front.jpg","front.png"}) {
            QString match; for(const auto& candidate:dir.entryList(QDir::Files,QDir::Name)) if(candidate.compare(name,Qt::CaseInsensitive)==0) {match=candidate;break;}
            if(match.isEmpty()) continue; QFile file(dir.filePath(match)); if(!file.open(QIODevice::ReadOnly) || file.size()>32*1024*1024) continue;
            result.cover=decodeCover(file.readAll(),edge);
            if(!result.cover.isNull()) { result.coverSource="Carátula de la carpeta"; break; }
        }
        if(!result.cover.isNull()) break;
        }
    }
    return result;
}
QColor coverAccent(const QImage& image) {
    if(image.isNull()) return QColor("#a9f5c2");
    const auto small=image.scaled(48,48,Qt::IgnoreAspectRatio,Qt::SmoothTransformation);
    struct Bin { double weight=0,h=0,s=0; }; std::array<Bin,12> bins{};
    for(int y=0;y<small.height();++y) for(int x=0;x<small.width();++x) {
        const QColor c=small.pixelColor(x,y); const double h=c.hsvHueF(),s=c.hsvSaturationF(),v=c.valueF();
        if(c.alpha()<128 || h<0 || s<0.15 || v<0.15) continue;
        const int i=std::min(11,int(h*12)); const double w=s*v; bins[i].weight+=w; bins[i].h+=h*w; bins[i].s+=s*w;
    }
    const auto best=std::max_element(bins.begin(),bins.end(),[](const Bin& a,const Bin& b){return a.weight<b.weight;});
    if(best->weight==0) return QColor("#d1d8e1");
    return QColor::fromHsvF(best->h/best->weight,std::clamp(best->s/best->weight,0.28,0.65),0.92);
}
