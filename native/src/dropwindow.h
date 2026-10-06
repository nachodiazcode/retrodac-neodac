#pragma once
#include <QWidget>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileInfo>
#include <functional>
inline bool supportedTrack(const QString& path) {
    const QFileInfo file(path);
    const auto ext=file.suffix().toLower();
    return file.isFile() && (ext=="mp3" || ext=="flac" || ext=="wav");
}
class DropWindow : public QWidget {
public:
    std::function<void(const QStringList&)> onFiles;
    DropWindow() { setAcceptDrops(true); }
protected:
    void dragEnterEvent(QDragEnterEvent* event) override {
        for(const auto& url:event->mimeData()->urls())
            if(url.isLocalFile() && supportedTrack(url.toLocalFile())) { event->acceptProposedAction(); return; }
    }
    void dropEvent(QDropEvent* event) override {
        QStringList paths;
        for(const auto& url:event->mimeData()->urls())
            if(url.isLocalFile() && supportedTrack(url.toLocalFile())) paths.append(url.toLocalFile());
        if(!paths.isEmpty() && onFiles) { onFiles(paths); event->acceptProposedAction(); }
    }
};
