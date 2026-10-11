#pragma once
#include <QWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileInfo>
#include <functional>
#include <QDirIterator>
#include <QCollator>
#include <QSet>
#include <algorithm>
inline bool supportedTrack(const QString& path) {
    const QFileInfo file(path);
    const auto ext=file.suffix().toLower();
    return file.isFile() && (ext=="mp3" || ext=="flac" || ext=="wav" || ext=="m4a" || ext=="alac");
}
inline QStringList expandAudioInputs(const QStringList& inputs) {
    QStringList result; QSet<QString> seen; QCollator order(QLocale("en_US")); order.setNumericMode(true); order.setCaseSensitivity(Qt::CaseInsensitive);
    auto append=[&](const QString& path) {
        const QFileInfo file(path); if(!supportedTrack(path)) return;
        const QString key=file.canonicalFilePath(); if(key.isEmpty() || seen.contains(key)) return;
        seen.insert(key); result.append(file.absoluteFilePath());
    };
    for(const auto& input:inputs) {
        const QFileInfo file(input);
        if(file.isDir()) {
            QStringList tracks; QDirIterator it(file.absoluteFilePath(),QDir::Files|QDir::NoSymLinks,QDirIterator::Subdirectories);
            while(it.hasNext()) {const QString path=it.next(); if(supportedTrack(path)) tracks.append(path);}
            std::stable_sort(tracks.begin(),tracks.end(),[&](const QString& a,const QString& b){return order.compare(a,b)<0;});
            for(const auto& track:tracks) append(track);
        } else append(input);
    }
    return result;
}
class DropWindow : public QWidget {
public:
    std::function<void(const QStringList&)> onFiles;
    DropWindow() { setAcceptDrops(true); }
protected:
    void dragEnterEvent(QDragEnterEvent* event) override {
        for(const auto& url:event->mimeData()->urls())
            if(url.isLocalFile() && (supportedTrack(url.toLocalFile()) || QFileInfo(url.toLocalFile()).isDir())) { event->acceptProposedAction(); return; }
    }
    void dropEvent(QDropEvent* event) override {
        QStringList paths;
        for(const auto& url:event->mimeData()->urls())
            if(url.isLocalFile() && (supportedTrack(url.toLocalFile()) || QFileInfo(url.toLocalFile()).isDir())) paths.append(url.toLocalFile());
        const auto tracks=expandAudioInputs(paths);
        if(!tracks.isEmpty() && onFiles) { onFiles(tracks); event->acceptProposedAction(); }
    }
};
