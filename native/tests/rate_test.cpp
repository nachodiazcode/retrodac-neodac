#include "native_stream.h"
#include "probe.h"
#include <QCoreApplication>
#include <QMediaDevices>
#include <QAudioDevice>
#include <QRegularExpression>
#include <QTimer>
#include <QDebug>
int main(int argc,char** argv) {
 QCoreApplication app(argc,argv); const auto output=QMediaDevices::defaultAudioOutput();
 if(output.isNull()) return 2;
 const auto before=AudioProbe::device(output.id());
 const auto match=QRegularExpression("([0-9]+) Hz").match(before); if(!match.hasMatch()) return 2;
 const int original=match.captured(1).toInt(); const int target=original==48000?44100:48000;
 DeviceRateGuard guard; qInfo()<<guard.request(output.id(),target);
 QTimer::singleShot(700,[&] {
   const bool changed=AudioProbe::device(output.id()).contains(QString::number(target)+" Hz");
   guard.restore();
   QTimer::singleShot(700,[&,changed] {
      const bool restored=AudioProbe::device(output.id()).contains(QString::number(original)+" Hz");
      qInfo()<<"Rate change:"<<changed<<"restored:"<<restored<<"original:"<<original;
      app.exit(changed && restored?0:1);
   });
 }); return app.exec();
}
