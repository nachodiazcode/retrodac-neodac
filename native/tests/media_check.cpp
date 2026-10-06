#include <QApplication>
#include <QAudioOutput>
#include <QMediaPlayer>
#include <QTimer>
#include <QUrl>
#include <QDebug>
int main(int argc,char** argv) {
 QApplication app(argc,argv); if(argc!=2) return 2;
 QAudioOutput output; output.setVolume(0); QMediaPlayer player; player.setAudioOutput(&output);
 QObject::connect(&player,&QMediaPlayer::errorOccurred,[&](QMediaPlayer::Error,const QString& e){ qCritical()<<e; app.exit(1); });
 QObject::connect(&player,&QMediaPlayer::mediaStatusChanged,[&](QMediaPlayer::MediaStatus s){ if(s==QMediaPlayer::EndOfMedia) { if(player.duration()<=0) app.exit(1); else { qInfo()<<"Decoded and played"<<player.duration()<<"ms"; app.exit(0); } } });
 QTimer::singleShot(15000,[&]{ qCritical()<<"Playback timeout"; app.exit(1); });
 player.setSource(QUrl::fromLocalFile(QString::fromLocal8Bit(argv[1]))); player.play(); return app.exec();
}
