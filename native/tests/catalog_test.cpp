#include "catalog.h"
#include <QCoreApplication>
#include <QFile>
#include <QDir>
#include <QBuffer>
#include <QCryptographicHash>
#include <fileref.h>
#include <tag.h>
#include <tpropertymap.h>
#include <tvariant.h>
#include <iostream>
static QByteArray hash(const QString& path){QFile f(path); f.open(QIODevice::ReadOnly); QCryptographicHash h(QCryptographicHash::Sha256); h.addData(&f); return h.result();}
int main(int argc,char** argv) {
 QCoreApplication app(argc,argv); if(argc!=5) return 2;
 const QString folder=QString::fromLocal8Bit(argv[4]); QDir().mkpath(folder);
 QImage cover(128,128,QImage::Format_RGB32); cover.fill(QColor("#db823b"));
 QByteArray png; QBuffer buffer(&png); buffer.open(QIODevice::WriteOnly); cover.save(&buffer,"PNG");
 for(int i=1;i<=3;++i) {
  const QString source=QString::fromLocal8Bit(argv[i]); const QString target=folder+"/demo."+QFileInfo(source).suffix();
  QFile::remove(target); if(!QFile::copy(source,target)) return 3;
  {
   const auto bytes=QFile::encodeName(target); TagLib::FileRef file(bytes.constData(),false); if(file.isNull()) return 4;
   auto props=file.properties(); props["TITLE"]={TagLib::String("Sesión estéreo",TagLib::String::UTF8)}; props["ARTIST"]={"RetroDAC"}; props["ALBUM"]={"NeoDAC Demo"}; props["ALBUMARTIST"]={"RetroDAC Studio"}; props["COMPOSER"]={"Equipo de pruebas"};
   file.setProperties(props); TagLib::VariantMap picture; picture["data"]=TagLib::ByteVector(png.constData(),unsigned(png.size())); picture["pictureType"]="Front Cover"; picture["mimeType"]="image/png";
   if(!file.setComplexProperties("PICTURE",{picture}) || !file.save()) return 5;
  }
  const auto before=hash(target); const auto info=readTrackInfo(target); const auto after=hash(target);
  if(info.title!="Sesión estéreo" || info.artist!="RetroDAC" || info.album!="NeoDAC Demo" || info.albumArtist!="RetroDAC Studio" || info.composer!="Equipo de pruebas" || info.cover.isNull() || before!=after) return 6;
  const QColor color=coverAccent(info.cover); if(color.hsvHueF()<0.04 || color.hsvHueF()>0.12) return 7;
 }
 const QString plain=folder+"/plain.wav"; QFile::remove(plain); QFile::copy(QString::fromLocal8Bit(argv[1]),plain); cover.save(folder+"/folder.jpg");
 const auto fallback=readTrackInfo(plain); if(fallback.cover.isNull() || fallback.coverSource!="Carátula de la carpeta") return 8;
 const QString albumFolder=folder+"/Folder Album"; QDir().mkpath(albumFolder+"/Disc 1");
 const QString track=albumFolder+"/Disc 1/01.wav"; QFile::remove(track); QFile::copy(QString::fromLocal8Bit(argv[1]),track); cover.save(albumFolder+"/Folder.JPG");
 const auto inferred=readTrackInfo(track); if(inferred.album!="Folder Album" || !inferred.albumFromFolder || inferred.cover.isNull()) return 10;
 if(readTrackInfo(folder+"/demo.flac").albumFromFolder) return 11;
 if(!readTrackInfo(folder+"/missing.flac").cover.isNull()) return 9;
 std::cout<<"WAV/FLAC/MP3 tags, embedded covers, folder cover, Unicode, palette and read-only integrity verified\n";
}
