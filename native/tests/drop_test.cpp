#include "dropwindow.h"
#include <QApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QUrl>
#include <QDebug>
int main(int argc,char** argv) {
    QApplication app(argc,argv); QTemporaryDir directory;
    QStringList expected;
    for(const auto& name:{"one.mp3","two.FLAC","three.wav","ignore.txt"}) {
        const auto path=directory.filePath(name); QFile file(path); if(!file.open(QIODevice::WriteOnly)) return 1;
        if(supportedTrack(path)) expected<<path;
    }
    DropWindow window; QStringList received;
    window.onFiles=[&](const QStringList& files){received=files;}; window.show();
    QMimeData mime; QList<QUrl> urls;
    for(const auto& path:expected) urls<<QUrl::fromLocalFile(path);
    urls<<QUrl::fromLocalFile(directory.filePath("ignore.txt"))<<QUrl("https://example.com/audio.mp3"); mime.setUrls(urls);
    QDragEnterEvent enter(QPoint(10,10),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(&window,&enter); if(!enter.isAccepted()) return 1;
    QDropEvent drop(QPointF(10,10),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(&window,&drop);
    if(!drop.isAccepted() || received!=expected) return 1;
    qInfo()<<"Multiple local audio files accepted in order; unsupported and remote inputs ignored";
    return 0;
}
