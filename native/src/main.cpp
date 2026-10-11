#include "wav.h"
#include "catalog.h"
#include <QHash>
#include <QSet>
#include "native_stream.h"
#include <QCheckBox>
#include <QPainter>
#include <QIcon>
#include <QElapsedTimer>
#include "probe.h"
#include "spectral_dialog.h"
#include "meter.h"
#include <QScreen>
#include <QTextStream>
#include <QtConcurrent>
#include <QFutureWatcher>
#ifdef __APPLE__
#include "MusicKitBridge.h"
#endif
#include <QLineEdit>
#include <QScrollArea>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include "dropwindow.h"
#include <QListWidget>
#include <functional>
#include <QDebug>
#include <QApplication>
#include <QAudioSink>
#include <QMediaPlayer>
#include <QAudioOutput>
#include <QUrl>
#include <QAudioDevice>
#include <QMediaDevices>
#include <QBuffer>
#include <QComboBox>
#include <QFileDialog>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTimer>
#include <QFileInfo>
#include <QFile>
#include <QDir>
#include <QMessageBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QEventLoop>
#include <QUrlQuery>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QRegularExpression>
#include <memory>
#include <limits>
static QDir albumFolderFor(const QString& path) {
    QDir dir=QFileInfo(path).absoluteDir();
    const QRegularExpression disc("^(?:cd|disc|disk|disco)[ _-]*[0-9]+$",QRegularExpression::CaseInsensitiveOption);
    if(disc.match(dir.dirName()).hasMatch()) dir.cdUp();
    return dir;
}
static QByteArray httpGet(QNetworkAccessManager& manager,const QUrl& url,int timeoutMs=8000) {
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,"RetroDAC/0.15 (macOS)");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply=manager.get(request);
    QEventLoop loop; QTimer timer; timer.setSingleShot(true);
    QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    QObject::connect(&timer,&QTimer::timeout,&loop,&QEventLoop::quit);
    timer.start(timeoutMs); loop.exec();
    QByteArray data;
    if(reply->isFinished() && reply->error()==QNetworkReply::NoError) data=reply->readAll();
    if(!reply->isFinished()) reply->abort();
    reply->deleteLater();
    return data;
}
struct CoverCandidate { QString collection,artist,artwork,date; };
static QString hiResArtwork(const QString& url,int size) { return QString(url).replace("100x100bb",QString("%1x%1bb").arg(size)); }
static QVector<CoverCandidate> searchItunesCovers(QNetworkAccessManager& manager,const QString& term) {
    if(term.trimmed().isEmpty()) return {};
    QUrl url("https://itunes.apple.com/search"); QUrlQuery query;
    query.addQueryItem("term",term.trimmed()); query.addQueryItem("entity","album"); query.addQueryItem("limit","8"); query.addQueryItem("country","US");
    url.setQuery(query);
    const auto data=httpGet(manager,url);
    QJsonParseError error; const auto document=QJsonDocument::fromJson(data,&error);
    if(error.error!=QJsonParseError::NoError || !document.isObject()) return {};
    QVector<CoverCandidate> results;
    for(const auto& value:document.object().value("results").toArray()) {
        const auto object=value.toObject(); const QString artwork=object.value("artworkUrl100").toString();
        if(artwork.isEmpty()) continue;
        results.append({object.value("collectionName").toString(),object.value("artistName").toString(),artwork,object.value("releaseDate").toString().left(4)});
    }
    return results;
}
int main(int argc, char** argv) {
    QApplication app(argc,argv);
    QApplication::setApplicationName("RetroDAC");
    DropWindow window; window.setWindowTitle("RetroDAC · 0.15"); window.resize(760,910);
    const QString modernStyle=QString::fromUtf8(R"(
        QWidget{background:#11181c;color:#edf2ed;font-family:Arial;font-size:13px;}
        QLabel#brand{font-size:26px;font-weight:bold;color:#a9f5c2;}
        QLabel#subtitle{color:#91a19a;font-size:12px;}
        QLabel#display{background:#1c292b;border:1px solid #354b45;border-radius:14px;padding:22px;font-size:23px;font-weight:bold;color:#f2f5e9;}
        QPushButton{background:#25332f;border:1px solid #40544c;border-radius:8px;padding:10px 14px;}
        QPushButton:hover{background:#33473e;border-color:#9bd8ad;}
        QPushButton:pressed{background:#17281f;}
        QPushButton:disabled{color:#728078;border-color:#29382f;}
        QPushButton#primary{background:#b6f1bb;color:#10251b;font-weight:bold;font-size:16px;}
        QPushButton#primary:disabled{background:#374c3e;color:#859789;}
        QComboBox,QLineEdit{background:#1b2629;border:1px solid #354841;border-radius:8px;padding:9px;color:#edf2ed;}
        QComboBox QAbstractItemView{background:#1b2629;selection-background-color:#365342;}
        QListWidget{background:#172125;border:1px solid #30443c;border-radius:10px;padding:6px;outline:0;}
        QListWidget::item{padding:10px;border-bottom:1px solid #24332d;}
        QListWidget::item:selected{background:#344e3e;color:#d9ffdd;border-radius:6px;}
        QListWidget::item:hover{background:#253a30;}
        QSlider::groove:horizontal{height:5px;background:#34463e;border-radius:2px;}
        QSlider::sub-page:horizontal{background:#a9f5c2;border-radius:2px;}
        QSlider::handle:horizontal{background:#d2f5c8;width:13px;margin:-4px 0;border-radius:6px;}
        QCheckBox{spacing:8px;color:#bdc9c2;}
    )");
    window.setStyleSheet(modernStyle);
    auto* outer=new QVBoxLayout(&window); outer->setContentsMargins(0,0,0,0);
    auto* scroll=new QScrollArea; scroll->setWidgetResizable(true); scroll->setFrameShape(QFrame::NoFrame); outer->addWidget(scroll);
    auto* content=new QWidget; scroll->setWidget(content);
    auto* layout=new QVBoxLayout(content); layout->setContentsMargins(24,20,24,20); layout->setSpacing(10);
    auto* heading=new QHBoxLayout;
    auto* brand=new QLabel("RetroDAC"); brand->setObjectName("brand"); heading->addWidget(brand); heading->addStretch();
    auto* badge=new QLabel("LOCAL AUDIO  /  0.15"); badge->setObjectName("subtitle"); heading->addWidget(badge); layout->addLayout(heading);
    auto* themeRow=new QHBoxLayout; themeRow->addWidget(new QLabel("Tema"));
    auto* themes=new QComboBox; themes->addItems({"Menta · original","Winamp clásico","Ámbar · estudio","Claro · plata","NeoDAC · colores del álbum"}); themeRow->addWidget(themes,1); layout->addLayout(themeRow);
    auto* subtitle=new QLabel("Dale espacio a tu música."); subtitle->setObjectName("subtitle"); layout->addWidget(subtitle);
    TrackInfo currentInfo; QHash<QString,TrackInfo> catalog; QHash<QString,QIcon> albumIcons;
    auto* coverRow=new QHBoxLayout; auto* cover=new QLabel("♪"); cover->setObjectName("cover"); cover->setAlignment(Qt::AlignCenter); cover->setFixedSize(112,112); coverRow->addWidget(cover);
    auto* titleStack=new QVBoxLayout; coverRow->addLayout(titleStack,1); layout->addLayout(coverRow);
    auto* display=new QLabel("Arrastra tus canciones para empezar"); display->setObjectName("display"); display->setTextFormat(Qt::PlainText); display->setWordWrap(true); titleStack->addWidget(display);
    auto* credits=new QLabel("Artista, álbum y compositor cuando el archivo incluya etiquetas"); credits->setTextFormat(Qt::PlainText); credits->setWordWrap(true); credits->setObjectName("subtitle"); titleStack->addWidget(credits);
    auto* info=new QLabel("MP3, FLAC, ALAC y WAV · reproducción sin efectos añadidos"); info->setWordWrap(true); info->setObjectName("subtitle"); layout->addWidget(info);
    auto* seek=new QSlider(Qt::Horizontal); seek->setRange(0,1000); seek->setEnabled(false); seek->setToolTip("Arrastra para cambiar de posición"); layout->addWidget(seek);
    auto* timeline=new QHBoxLayout; auto* position=new QLabel("00:00 / 00:00"); auto* stateLabel=new QLabel("DETENIDO · sin efectos");
    position->setObjectName("subtitle"); stateLabel->setObjectName("subtitle"); timeline->addWidget(position); timeline->addStretch(); timeline->addWidget(stateLabel); layout->addLayout(timeline);
    auto* row=new QHBoxLayout; layout->addLayout(row);
    auto* previous=new QPushButton; auto* play=new QPushButton; play->setObjectName("primary");
    auto* pause=new QPushButton; auto* stop=new QPushButton; auto* next=new QPushButton;
    auto transportIcon=[](int action, const QColor& color) {
        QPixmap pixmap(48,48); pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap); painter.setRenderHint(QPainter::Antialiasing); painter.setPen(Qt::NoPen); painter.setBrush(color);
        auto triangle=[&](int left,int right) { QPolygon polygon; polygon<<QPoint(left,10)<<QPoint(right,24)<<QPoint(left,38); painter.drawPolygon(polygon); };
        if(action==0) { painter.drawRect(9,10,5,28); triangle(37,17); }
        if(action==1) triangle(14,37);
        if(action==2) { painter.drawRect(12,10,8,28); painter.drawRect(28,10,8,28); }
        if(action==3) painter.drawRect(11,11,26,26);
        if(action==4) { triangle(11,31); painter.drawRect(34,10,5,28); }
        return QIcon(pixmap);
    };
    const QList<QPushButton*> transportButtons{previous,play,pause,stop,next};
    const QStringList transportNames{"Anterior","Reproducir","Pausar","Detener","Siguiente"};
    for(int i=0;i<transportButtons.size();++i) {
        auto* button=transportButtons[i]; button->setIcon(transportIcon(i,i==1?QColor("#173b28"):QColor("#edf2ed")));
        button->setIconSize(QSize(24,24)); button->setMinimumHeight(44);
        button->setToolTip(transportNames[i]); button->setAccessibleName(transportNames[i]);
    }
    row->addWidget(previous); row->addWidget(play,2); row->addWidget(pause); row->addWidget(stop); row->addWidget(next);
    play->setEnabled(false); pause->setEnabled(false); stop->setEnabled(false);
    auto* meter=new LevelMeter; meter->setMinimumHeight(60); layout->addWidget(meter);
    auto* volumeRow=new QHBoxLayout;
    auto* volume=new QSlider(Qt::Horizontal); volume->setRange(0,100); volume->setValue(35);
    auto* volumeLabel=new QLabel("Volumen: 35 %"); auto* mute=new QPushButton("Silenciar");
    volumeRow->addWidget(volumeLabel); volumeRow->addWidget(volume,1); volumeRow->addWidget(mute); layout->addLayout(volumeRow); int beforeMute=35;
    QObject::connect(mute,&QPushButton::clicked,[&] { if(volume->value()>0) {beforeMute=volume->value();volume->setValue(0);} else volume->setValue(beforeMute); });
    auto* playlistHeading=new QHBoxLayout; auto* playlistCount=new QLabel("Tu playlist · 0 canciones");
    playlistHeading->addWidget(playlistCount); playlistHeading->addStretch();
    auto* open=new QPushButton("+ Añadir"); open->setShortcut(QKeySequence::Open); open->setToolTip("Añadir varios archivos · ⌘O en Mac");
    auto* remove=new QPushButton("Quitar selección"); auto* clearList=new QPushButton("Limpiar lista"); remove->setEnabled(false); clearList->setEnabled(false); playlistHeading->addWidget(open); playlistHeading->addWidget(remove); playlistHeading->addWidget(clearList); layout->addLayout(playlistHeading);
    auto* search=new QLineEdit; search->setPlaceholderText("Buscar en tu playlist…"); search->setClearButtonEnabled(true); layout->addWidget(search);
    auto* libraryRow=new QHBoxLayout; auto* groupBy=new QComboBox; groupBy->addItems({"Todas las canciones","Álbumes","Artistas","Compositores"});
    auto* groupValue=new QComboBox; libraryRow->addWidget(groupBy); libraryRow->addWidget(groupValue,1); layout->addLayout(libraryRow);
    auto* albumShelf=new QListWidget; albumShelf->setViewMode(QListView::IconMode); albumShelf->setFlow(QListView::LeftToRight); albumShelf->setWrapping(false); albumShelf->setIconSize(QSize(72,72)); albumShelf->setGridSize(QSize(155,125)); albumShelf->setFixedHeight(145); albumShelf->setAcceptDrops(false); albumShelf->viewport()->setAcceptDrops(false); albumShelf->hide(); layout->addWidget(albumShelf);
    auto* playlist=new QListWidget; playlist->setAcceptDrops(false); playlist->viewport()->setAcceptDrops(false); playlist->setSelectionMode(QAbstractItemView::ExtendedSelection); playlist->setMinimumHeight(150); layout->addWidget(playlist,1);
    auto applyFilter=[&] {
        for(int i=0;i<playlist->count();++i) {
            auto* item=playlist->item(i); const auto path=item->data(Qt::UserRole).toString(); const auto meta=catalog.value(path);
            QString key; if(groupBy->currentIndex()==1) key=meta.albumKey(); if(groupBy->currentIndex()==2) key=meta.artist; if(groupBy->currentIndex()==3) key=meta.composer;
            const bool groupMatch=groupValue->currentIndex()<=0 || key==groupValue->currentData().toString();
            const bool hidden=!groupMatch || !(meta.searchable()+" "+QFileInfo(path).fileName()).contains(search->text(),Qt::CaseInsensitive);
            item->setHidden(hidden); if(hidden) item->setSelected(false);
        }
    };
    auto refreshLibrary=[&] {
        const auto selected=groupValue->currentData(); QSignalBlocker blocked(groupValue); groupValue->clear(); groupValue->addItem("Todos",QString{});
        QMap<QString,QString> groups; QMap<QString,QString> albumPaths; QMap<QString,QString> albumLabels;
        for(int i=0;i<playlist->count();++i) {
            const auto path=playlist->item(i)->data(Qt::UserRole).toString(); const auto meta=catalog.value(path);
            QString key,label;
            if(groupBy->currentIndex()==1) { key=meta.albumKey(); label=(meta.album.isEmpty()?"Álbum sin etiqueta":meta.album)+" · "+(meta.albumArtist.isEmpty()?"Artista sin etiqueta":meta.albumArtist); }
            if(groupBy->currentIndex()==2) { key=meta.artist; label=key.isEmpty()?"Artista sin etiqueta":key; }
            if(groupBy->currentIndex()==3) { key=meta.composer; label=key.isEmpty()?"Compositor sin etiqueta":key; }
            if(groupBy->currentIndex()!=0) groups.insert(key,label);
            const QString albumKey=meta.albumKey(); if(!albumPaths.contains(albumKey)) { albumPaths.insert(albumKey,path); albumLabels.insert(albumKey,(meta.album.isEmpty()?"Sin álbum":meta.album)+"\n"+(meta.albumArtist.isEmpty()?"Sin artista":meta.albumArtist)); }
        }
        QList<QPair<QString,QString>> sorted; for(auto it=groups.begin();it!=groups.end();++it) sorted.append({it.value(),it.key()});
        std::sort(sorted.begin(),sorted.end(),[](const auto& a,const auto& b){return a.first.localeAwareCompare(b.first)<0;});
        for(const auto& entry:sorted) groupValue->addItem(entry.first,entry.second);
        const int restored=groupValue->findData(selected); if(restored>=0) groupValue->setCurrentIndex(restored);
        groupValue->setEnabled(groupBy->currentIndex()!=0); albumShelf->setVisible(groupBy->currentIndex()==1); albumShelf->clear();
        if(groupBy->currentIndex()==1) for(auto it=albumPaths.begin();it!=albumPaths.end();++it) {
            if(!albumIcons.contains(it.key())) {
                const auto meta=readTrackInfo(it.value(),true,96);
                QPixmap thumb(72,72); thumb.fill(QColor("#273b3c"));
                if(!meta.cover.isNull()) thumb=QPixmap::fromImage(meta.cover).scaled(72,72,Qt::KeepAspectRatio,Qt::SmoothTransformation);
                else { QPainter painter(&thumb); painter.setPen(QColor("#a9f5c2")); painter.drawText(thumb.rect(),Qt::AlignCenter,"♪"); }
                albumIcons.insert(it.key(),QIcon(thumb));
            }
            auto* item=new QListWidgetItem(albumIcons.value(it.key()),albumLabels.value(it.key()),albumShelf); item->setData(Qt::UserRole,it.key()); item->setToolTip(albumLabels.value(it.key()));
        }
        applyFilter();
    };
    QObject::connect(search,&QLineEdit::textChanged,[&](const QString&) {applyFilter();});
    QObject::connect(groupValue,qOverload<int>(&QComboBox::currentIndexChanged),[&](int){applyFilter();});
    QObject::connect(groupBy,qOverload<int>(&QComboBox::currentIndexChanged),[&](int){groupValue->setCurrentIndex(0); refreshLibrary();});
    QObject::connect(albumShelf,&QListWidget::itemClicked,[&](QListWidgetItem* item){groupValue->setCurrentIndex(groupValue->findData(item->data(Qt::UserRole)));});
    auto* hint=new QLabel("Arrastra archivos o carpetas · ⌘/Ctrl o Shift para seleccionar · Suprimir para quitar"); hint->setObjectName("subtitle"); hint->setWordWrap(true); layout->addWidget(hint);
    int currentTrack=-1;
    auto* outputRow=new QHBoxLayout; auto* outputLabel=new QLabel("Salida"); auto* outputs=new QComboBox;
    outputRow->addWidget(outputLabel); outputRow->addWidget(outputs,1); layout->addLayout(outputRow);
    auto* analyze=new QPushButton("Analizar fuente · espectrograma"); analyze->setEnabled(false);
    analyze->setToolTip("Lee el códec y busca cortes espectrales. No certifica la procedencia sin pérdida."); layout->addWidget(analyze);
    QObject::connect(analyze,&QPushButton::clicked,[&] {
        if(currentTrack>=0 && currentTrack<playlist->count()) showSpectralAnalysis(&window,playlist->item(currentTrack)->data(Qt::UserRole).toString());
    });
    QNetworkAccessManager network;
    auto* findCover=new QPushButton("Buscar carátula · iTunes"); findCover->setEnabled(false);
    findCover->setToolTip("Busca la carátula en iTunes por álbum y artista y la guarda como cover.jpg en la carpeta del álbum."); layout->addWidget(findCover);
#ifdef __APPLE__
    auto* appleMusic=new QPushButton("Apple Music · MusicKit"); layout->addWidget(appleMusic);
    appleMusic->setToolTip("Solicita autorización de MusicKit. MusicKit no entrega PCM del catálogo a este motor.");
    QObject::connect(appleMusic,&QPushButton::clicked,[&,appleMusic] {
        appleMusic->setEnabled(false);
        auto* watcher=new QFutureWatcher<QString>(&window);
        QObject::connect(watcher,&QFutureWatcher<QString>::finished,[&,appleMusic,watcher] {
            const QString text=watcher->result(); watcher->deleteLater(); appleMusic->setEnabled(true);
            info->setText(text); QMessageBox::information(&window,"Apple Music · MusicKit",text);
        });
        watcher->setFuture(QtConcurrent::run([] {
            const char* message=musickit_connect();
            const QString text=QString::fromUtf8(message?message:"Apple Music: sin respuesta");
            if(message) musickit_free(message);
            return text;
        }));
    });
#endif
    auto* details=new QPushButton("Mostrar diagnóstico y ajustes"); details->setCheckable(true); layout->addWidget(details);
    auto* autoRate=new QCheckBox("Ajustar frecuencia de la salida al archivo (macOS)"); autoRate->hide();
    autoRate->setToolTip("Puede afectar otras apps que usan esta salida. Intenta restaurar la frecuencia al detener.");
#ifndef __APPLE__
    autoRate->setEnabled(false);
#endif
    layout->addWidget(autoRate);
    auto* exclusive=new QCheckBox("Salida exclusiva · modo hog (macOS)"); exclusive->hide();
    exclusive->setToolTip("Solicita a Core Audio el control exclusivo del dispositivo. Otra app puede bloquearlo; al detener se libera.");
#ifndef __APPLE__
    exclusive->setEnabled(false);
#endif
    layout->addWidget(exclusive);
    auto* diagnostics=new QLabel; diagnostics->setTextFormat(Qt::PlainText); diagnostics->setWordWrap(true); diagnostics->setTextInteractionFlags(Qt::TextSelectableByMouse);
    diagnostics->setMinimumHeight(215); diagnostics->setStyleSheet("background:#17262a;color:#bad9cc;padding:12px;border:1px solid #38584a;border-radius:8px;font-family:Menlo;font-size:11px;"); layout->addWidget(diagnostics); diagnostics->hide();
    auto* meterNote=new QLabel("Picos del archivo decodificado · no mide la salida analógica"); meterNote->setObjectName("subtitle"); meterNote->setWordWrap(true); layout->addWidget(meterNote); meterNote->hide();
    auto* saveReport=new QPushButton("Guardar diagnóstico"); layout->addWidget(saveReport); saveReport->hide();
    QObject::connect(details,&QPushButton::toggled,[&](bool expanded) {
        diagnostics->setVisible(expanded); meterNote->setVisible(expanded); saveReport->setVisible(expanded); autoRate->setVisible(expanded); exclusive->setVisible(expanded);
        details->setText(expanded?"Ocultar diagnóstico y ajustes":"Mostrar diagnóstico y ajustes");
        content->adjustSize();
    });
    QList<QAudioDevice> devices;
    auto refresh=[&] {
        const auto old=outputs->currentData().toByteArray(); QSignalBlocker blocked(outputs);
        devices=QMediaDevices::audioOutputs(); outputs->clear();
        for(const auto& d:devices) outputs->addItem(d.description(),d.id());
        for(int i=0;i<devices.size();++i) if(devices[i].id()==old) outputs->setCurrentIndex(i);
    };
    refresh();
    QSettings settings("RetroDAC","Player");
    auto applyTheme=[&](int index) {
        QString style=modernStyle;
        if(index==1) style+=R"(
            QWidget{background:#292938;color:#d3d2d9;font-family:Menlo;font-size:12px;}
            QLabel#brand{color:#d4d5df;font-size:19px;}
            QLabel#subtitle{color:#a9a8b8;font-size:11px;}
            QLabel#display{background:#080d09;color:#41ff32;border:3px inset #727182;border-radius:0;padding:14px;font-family:Menlo;font-size:21px;}
            QPushButton{background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 #b8bccd,stop:1 #636878);border:2px outset #b5bacb;border-radius:0;color:#101420;padding:7px;}
            QPushButton:hover{background:#c3c8d5;border-color:#e1df9b;}
            QPushButton:pressed{border:2px inset #777b89;background:#606575;}
            QPushButton#primary{background:#9ca9b8;color:#101420;border-radius:0;}
            QPushButton:disabled,QPushButton#primary:disabled{background:#4c4d60;color:#77798d;border-color:#626376;}
            QComboBox,QLineEdit{background:#151521;color:#b8d9a3;border:2px inset #757587;border-radius:0;padding:7px;}
            QComboBox QAbstractItemView{background:#11131a;color:#44ff32;selection-background-color:#43445b;}
            QListWidget{background:#080b09;color:#40e82e;border:3px inset #727182;border-radius:0;padding:4px;font-family:Menlo;}
            QListWidget::item{padding:7px;border:0;}
            QListWidget::item:selected{background:#343751;color:#ffffff;border-radius:0;}
            QListWidget::item:hover{background:#202c22;}
            QSlider::groove:horizontal{background:#10131a;border:1px inset #717185;height:7px;border-radius:0;}
            QSlider::sub-page:horizontal{background:#ccab38;border-radius:0;}
            QSlider::handle:horizontal{background:#bec4d4;border:1px outset #eeeeee;width:12px;border-radius:0;}
        )";
        if(index==2) {
            const QList<QPair<QString,QString>> colors{{"#a9f5c2","#ffd285"},{"#b6f1bb","#efb65b"},{"#d2f5c8","#ffe0a1"},{"#11181c","#1e1914"},{"#172125","#282019"},{"#1c292b","#30271d"},{"#1b2629","#2c241c"},{"#344e3e","#594329"}};
            for(const auto& color:colors) style.replace(color.first,color.second);
        }
        if(index==3) style+=R"(
            QWidget{background:#e9edf0;color:#263442;}
            QLabel#brand{color:#216858;} QLabel#subtitle{color:#51616e;}
            QLabel#display{background:#ffffff;color:#263442;border-color:#bac8ce;}
            QPushButton{background:#627780;color:#ffffff;border-color:#526871;}
            QPushButton:hover{background:#496970;} QPushButton:disabled{background:#c4cdd2;color:#819099;}
            QPushButton#primary{background:#b6f1bb;color:#10251b;}
            QComboBox,QLineEdit{background:#ffffff;color:#263442;border-color:#b7c4cc;}
            QComboBox QAbstractItemView{background:#ffffff;color:#263442;selection-background-color:#cae3d8;}
            QListWidget{background:#ffffff;color:#263442;border-color:#b7c4cc;}
            QListWidget::item{border-color:#e1e8eb;} QListWidget::item:selected{background:#cae3d8;color:#173d30;}
            QListWidget::item:hover{background:#e4eee9;} QCheckBox{color:#263442;}
        )";
        if(index==4) {
            const QColor accent=coverAccent(currentInfo.cover); const double hue=std::max(0.0,double(accent.hsvHueF()));
            const QColor background=QColor::fromHsvF(hue,0.32,0.09),panel=QColor::fromHsvF(hue,0.34,0.15),selection=QColor::fromHsvF(hue,0.36,0.28);
            style.replace("#11181c",background.name()).replace("#172125",panel.name()).replace("#1c292b",panel.name()).replace("#1b2629",panel.name()).replace("#25332f",selection.name()).replace("#344e3e",selection.name());
            for(const auto& color:{"#a9f5c2","#b6f1bb","#d2f5c8"}) style.replace(color,accent.name());
            style+=QString("QLabel#cover{border:2px solid %1;border-radius:10px;background:%2;} QLabel#display{border-color:%1;} QSlider::sub-page:horizontal{background:%1;} QListWidget::item:selected{background:%3;color:#ffffff;}").arg(accent.name(),panel.name(),selection.name());
        } else style+="QLabel#cover{border:1px solid #718179;border-radius:8px;background:#192326;color:#a9f5c2;font-size:32px;}";
        window.setStyleSheet(style);
        diagnostics->setStyleSheet(index==3?"background:#ffffff;color:#263442;padding:12px;border:1px solid #b7c4cc;font-family:Menlo;font-size:11px;":"background:#11191b;color:#bad9cc;padding:12px;border:1px solid #38584a;font-family:Menlo;font-size:11px;");
        for(int i=0;i<5;++i) row->setStretch(i,index==1?1:(i==1?2:0));
        for(int i=0;i<transportButtons.size();++i) transportButtons[i]->setIcon(transportIcon(i,(i==1 || index==1)?QColor("#173b28"):QColor("#edf2ed")));
        meter->setAccent(index==4?coverAccent(currentInfo.cover):index==2?QColor("#ffd285"):index==1?QColor("#40ff20"):QColor("#78f2aa"));
        layout->setContentsMargins(index==1?16:24,index==1?16:20,index==1?16:24,index==1?16:20);
        subtitle->setText(index==1?"CLASSIC SKIN · RETRODAC PLAYER":index==4?(currentInfo.cover.isNull()?"NeoDAC · agrega una carátula para personalizar los colores":"NeoDAC · colores de la carátula"):"Dale espacio a tu música.");
    };
    QObject::connect(themes,qOverload<int>(&QComboBox::currentIndexChanged),applyTheme);
    QObject::connect(findCover,&QPushButton::clicked,[&] {
        if(currentTrack<0 || currentTrack>=playlist->count()) return;
        const QString path=playlist->item(currentTrack)->data(Qt::UserRole).toString();
        const QString album=currentInfo.album.trimmed();
        const QString artist=(currentInfo.albumArtist.isEmpty()?currentInfo.artist:currentInfo.albumArtist).trimmed();
        QString term=(album+" "+artist).trimmed(); if(term.isEmpty()) term=currentInfo.title.trimmed();
        if(term.isEmpty()) { QMessageBox::information(&window,"Carátula de iTunes","Carga una canción primero."); return; }
        findCover->setEnabled(false); info->setText("Buscando \""+term+"\" en iTunes…");
        const auto candidates=searchItunesCovers(network,term);
        findCover->setEnabled(true);
        if(candidates.isEmpty()) { info->setText("Sin resultados en iTunes para «"+term+"»"); QMessageBox::information(&window,"Carátula de iTunes","No se encontraron carátulas para «"+term+"»."); return; }
        QDialog dialog(&window); dialog.setWindowTitle("Elegir carátula · iTunes"); dialog.setMinimumWidth(440);
        auto* dialogLayout=new QVBoxLayout(&dialog);
        auto* dialogHeading=new QLabel(QString("Resultados para «%1»").arg(term)); dialogHeading->setObjectName("subtitle"); dialogHeading->setWordWrap(true); dialogLayout->addWidget(dialogHeading);
        auto* results=new QListWidget(&dialog); results->setViewMode(QListView::IconMode); results->setFlow(QListView::TopToBottom); results->setIconSize(QSize(96,96)); results->setGridSize(QSize(420,116)); results->setWordWrap(true); results->setSpacing(6);
        for(const auto& candidate:candidates) {
            QPixmap thumb(96,96); thumb.fill(QColor("#273b3c"));
            const auto image=QImage::fromData(httpGet(network,QUrl(candidate.artwork),5000));
            if(!image.isNull()) thumb=QPixmap::fromImage(image).scaled(96,96,Qt::KeepAspectRatio,Qt::SmoothTransformation);
            auto* item=new QListWidgetItem(QIcon(thumb),QString("%1\n%2%3").arg(candidate.collection.isEmpty()?"Álbum sin nombre":candidate.collection,candidate.artist,candidate.date.isEmpty()?QString{}:" · "+candidate.date));
            item->setData(Qt::UserRole,hiResArtwork(candidate.artwork,600)); results->addItem(item);
        }
        if(results->count()>0) results->setCurrentRow(0);
        dialogLayout->addWidget(results,1);
        auto* buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog); dialogLayout->addWidget(buttons);
        QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
        QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
        if(dialog.exec()!=QDialog::Accepted || !results->currentItem()) { info->setText("Selección de carátula cancelada"); return; }
        const QByteArray artwork=httpGet(network,QUrl(results->currentItem()->data(Qt::UserRole).toString()),15000);
        QImage image; image.loadFromData(artwork);
        if(image.isNull()) { QMessageBox::warning(&window,"Carátula de iTunes","No se pudo descargar la imagen."); return; }
        const QDir folder=albumFolderFor(path); const QString target=folder.filePath("cover.jpg");
        QFile output(target);
        if(!output.open(QIODevice::WriteOnly)) { QMessageBox::warning(&window,"Carátula de iTunes","No se pudo escribir en la carpeta del álbum:\n"+folder.path()+"\n"+output.errorString()); return; }
        output.write(artwork); output.close();
        currentInfo.cover=image.scaled(600,600,Qt::KeepAspectRatio,Qt::SmoothTransformation);
        currentInfo.coverSource="Carátula de iTunes · cover.jpg";
        cover->setPixmap(QPixmap::fromImage(currentInfo.cover).scaled(112,112,Qt::KeepAspectRatio,Qt::SmoothTransformation)); cover->setToolTip(currentInfo.coverSource);
        albumIcons.remove(currentInfo.albumKey()); refreshLibrary(); applyTheme(themes->currentIndex());
        info->setText("Carátula guardada como cover.jpg en la carpeta del álbum");
    });
    int themeIndex=std::clamp(settings.value("theme",0).toInt(),0,4);
    const int themeArg=app.arguments().indexOf("--theme");
    if(themeArg>=0 && themeArg+1<app.arguments().size()) themeIndex=std::clamp(app.arguments().at(themeArg+1).toInt(),0,4);
    themes->setCurrentIndex(themeIndex); applyTheme(themeIndex);
    const auto savedOutput=settings.value("output").toByteArray();
    for(int i=0;i<devices.size();++i) if(devices[i].id()==savedOutput) outputs->setCurrentIndex(i);
    QElapsedTimer nativeClock; qint64 nativePlayed=0;
    NativeStream native; DeviceRateGuard rateGuard; DeviceHogGuard hogGuard; bool nativeMode=false; qint64 positionBase=0; QString rateStatus="Frecuencia automática apagada"; QString exclusiveStatus="Salida exclusiva apagada";
    QBuffer buffer; std::unique_ptr<QAudioSink> sink; Wave wave; QString title;
    QAudioOutput mediaOutput; QMediaPlayer media; media.setAudioOutput(&mediaOutput);
    mediaOutput.setVolume(0.35); bool compressed=false;
    AudioProbe probe; QString sourceKind="Sin canción";
    auto updateDiagnostics=[&] {
        QString deviceText="Sin salida disponible";
        if(outputs->currentIndex()>=0 && outputs->currentIndex()<devices.size()) {
            const auto device=devices.at(outputs->currentIndex()); const auto preferred=device.preferredFormat();
            deviceText=QString("Salida elegida: %1\n%2\nQt (preferido, no activo): %3 Hz · %4 bits · %5 canales")
                .arg(device.description(),AudioProbe::device(device.id())).arg(preferred.sampleRate()).arg(preferred.bytesPerSample()*8).arg(preferred.channelCount());
        }
        diagnostics->setText(QString("DIAGNÓSTICO DE SEÑAL\n%1 · %2\n%3\n%4\nGanancia digital: %5 % · efectos de audio: apagados\nRuta: compartida · conversiones del sistema: no verificadas\nIntegridad bit-perfect y calidad analógica: no verificadas")
            .arg(title.isEmpty()?"Sin canción":title,sourceKind,probe.source,deviceText).arg(volume->value())+"\n"+rateStatus+"\n"+exclusiveStatus+(nativeMode?QString("\nPrelectura: %1 ms · lecturas sin datos: %2 (no mide el DAC)").arg(native.bufferedMilliseconds()).arg(native.starvationCount()):QString{}));
    };
    QObject::connect(saveReport,&QPushButton::clicked,[&] {
        updateDiagnostics(); const auto path=QFileDialog::getSaveFileName(&window,"Guardar diagnóstico", "RetroDAC-diagnostico.txt","Texto (*.txt)");
        if(path.isEmpty()) return; QFile file(path);
        if(!file.open(QIODevice::WriteOnly|QIODevice::Text)) { QMessageBox::warning(&window,"Diagnóstico",file.errorString()); return; }
        QTextStream stream(&file); stream<<"RetroDAC 0.15\n"<<diagnostics->text()<<"\n";
    });
    updateDiagnostics();
    quint64 transportGeneration=0;
    auto halt=[&] { nativeClock.invalidate(); nativePlayed=0; ++transportGeneration; stateLabel->setText("DETENIDO · sin efectos"); meter->setPeaks({0,0}); media.stop(); if(sink) sink->stop(); sink.reset(); rateGuard.restore(); hogGuard.release(); buffer.close(); pause->setEnabled(false); stop->setEnabled(false); };
    auto loadTrack=[&](const QString& path) -> bool {
        halt(); nativeMode=false; positionBase=0; compressed=false; wave=Wave{}; media.setSource(QUrl{}); play->setEnabled(false);
        seek->setEnabled(false); seek->setValue(0);
        analyze->setEnabled(true); findCover->setEnabled(true);
        currentInfo=readTrackInfo(path); title=currentInfo.title;
        cover->clear(); if(currentInfo.cover.isNull()) cover->setText("♪"); else cover->setPixmap(QPixmap::fromImage(currentInfo.cover).scaled(112,112,Qt::KeepAspectRatio,Qt::SmoothTransformation));
        display->setToolTip(currentInfo.albumFromFolder?"Álbum tomado del nombre de la carpeta; el archivo no incluye etiqueta de álbum":"Álbum leído de las etiquetas del archivo");
        cover->setToolTip(currentInfo.cover.isNull()?"Sin carátula · admite cover.jpg o folder.jpg en la carpeta":currentInfo.coverSource);
        credits->setText((currentInfo.artist.isEmpty()?"Artista sin etiqueta":currentInfo.artist)+" · "+(currentInfo.album.isEmpty()?"Álbum sin etiqueta":currentInfo.album)+"\n"+(currentInfo.composer.isEmpty()?"Compositor sin etiqueta":"Compositor: "+currentInfo.composer));
        applyTheme(themes->currentIndex());
        probe.open(path); const auto ext=QFileInfo(path).suffix().toUpper();
        sourceKind=ext=="MP3"?"MP3 · compresión con pérdida":(ext=="FLAC"||ext=="M4A"||ext=="ALAC")?"FLAC/ALAC · compresión sin pérdida":"WAV · PCM";
        title=currentInfo.title; updateDiagnostics();
        meterNote->setText(probe.available()?"Picos del archivo decodificado antes del volumen · no mide el DAC":"Medición PCM no disponible en este backend · no mide el DAC");
#ifdef __APPLE__
        if(!native.load(path)) { info->setText(native.failure()); display->setText(title); return false; }
        nativeMode=true; display->setText(title); play->setEnabled(true); seek->setEnabled(true);
        position->setText("Listo para reproducir");
        info->setText(QString("%1 · %2 kHz · %3 canales · sin efectos añadidos").arg(QFileInfo(path).suffix().toUpper()).arg(native.format().sampleRate()/1000.0,0,'f',1).arg(native.format().channelCount()));
        return true;
#endif
        if(QFileInfo(path).suffix().compare("wav",Qt::CaseInsensitive)!=0) {
            halt(); compressed=true; wave=Wave{}; title=QFileInfo(path).fileName();
            media.setSource(QUrl::fromLocalFile(path)); display->setText(title);
            play->setEnabled(true); position->setText("Cargando audio…");
            info->setText("MP3/FLAC → decodificador del sistema → salida seleccionada.\nEl formato al DAC depende del sistema; no se garantiza bit-perfect.");
            return true;
        }
        try {
            auto next=readWave(QFile::encodeName(path).toStdString());
            expandPacked24(next);
            if(next.pcm.size()>size_t(std::numeric_limits<int>::max())) throw std::runtime_error("Archivo demasiado grande para este prototipo.");
            halt(); compressed=false; media.setSource(QUrl{}); wave=std::move(next); title=QFileInfo(path).fileName();
            buffer.setData(QByteArray(wave.pcm.data(),int(wave.pcm.size())));
            display->setText(title); play->setEnabled(true); position->setText("Listo para reproducir");
            return true;
        } catch(const std::exception& e) { info->setText(QString::fromUtf8(e.what())); return false; }
    };
    auto activate=[&](int index, bool start) {
        if(index<0 || index>=playlist->count()) return;
        currentTrack=index; playlist->setCurrentRow(index,QItemSelectionModel::ClearAndSelect);
        if(loadTrack(playlist->item(index)->data(Qt::UserRole).toString()) && start) play->click();
    };
    auto addTracks=[&](const QStringList& paths) {
        const bool empty=playlist->count()==0;
        for(const auto& path:paths) {
            if(!supportedTrack(path)) continue;
            const QString absolute=QFileInfo(path).absoluteFilePath(); if(!catalog.contains(absolute)) catalog.insert(absolute,readTrackInfo(absolute,false));
            const auto meta=catalog.value(absolute); const QString label=meta.title+(meta.artist.isEmpty()?"":" — "+meta.artist)+(meta.album.isEmpty()?"":"\n"+meta.album);
            auto* item=new QListWidgetItem(label,playlist);
            item->setData(Qt::UserRole,QFileInfo(path).absoluteFilePath()); item->setToolTip(path);
        }
        playlistCount->setText(QString("Tu playlist · %1 %2").arg(playlist->count()).arg(playlist->count()==1?"canción":"canciones"));
        refreshLibrary();
        clearList->setEnabled(playlist->count()>0);
        if(empty && playlist->count()>0) activate(0,false);
    };
    window.onFiles=[&](const QStringList& paths) {
        addTracks(paths);
        groupBy->setCurrentIndex(1); refreshLibrary();
        QSet<QString> albumKeys; for(const auto& path:paths) albumKeys.insert(catalog.value(QFileInfo(path).absoluteFilePath()).albumKey());
        search->clear(); groupValue->setCurrentIndex(0);
        if(albumKeys.size()==1) groupValue->setCurrentIndex(groupValue->findData(*albumKeys.begin()));
    };
    QObject::connect(open,&QPushButton::clicked,[&] {
        addTracks(QFileDialog::getOpenFileNames(&window,"Añadir canciones",{},"Audio (*.mp3 *.flac *.wav *.m4a *.alac);;Todos los archivos (*)"));
    });
    QObject::connect(playlist,&QListWidget::itemDoubleClicked,[&](QListWidgetItem* item) { activate(playlist->row(item),true); });
    auto resetEmpty=[&] { analyze->setEnabled(false); findCover->setEnabled(false);
        halt(); media.setSource(QUrl{}); wave=Wave{}; currentTrack=-1; title.clear(); sourceKind="Sin canción";
        nativeMode=false; positionBase=0; probe.open(QString{}); play->setEnabled(false); seek->setEnabled(false); seek->setValue(0);
        currentInfo=TrackInfo{}; cover->clear(); cover->setText("♪"); credits->setText("Artista, álbum y compositor cuando el archivo incluya etiquetas"); applyTheme(themes->currentIndex());
        display->setText("Arrastra tus canciones para empezar"); position->setText("00:00 / 00:00");
        info->setText("MP3, FLAC, ALAC y WAV · reproducción sin efectos añadidos"); updateDiagnostics();
    };
    auto updateList=[&] {
        playlistCount->setText(QString("Tu playlist · %1 %2").arg(playlist->count()).arg(playlist->count()==1?"canción":"canciones"));
        clearList->setEnabled(playlist->count()>0); remove->setEnabled(!playlist->selectedItems().isEmpty()); refreshLibrary();
    };
    QObject::connect(playlist,&QListWidget::itemSelectionChanged,[&] {
        const int count=playlist->selectedItems().size(); remove->setEnabled(count>0);
        remove->setText(count>0?QString("Quitar (%1)").arg(count):"Quitar selección");
    });
    QObject::connect(remove,&QPushButton::clicked,[&] {
        auto selected=playlist->selectedItems(); if(selected.isEmpty()) return;
        auto* active=currentTrack>=0 && currentTrack<playlist->count()?playlist->item(currentTrack):nullptr;
        const bool removesActive=selected.contains(active); const int oldIndex=currentTrack;
        if(removesActive) halt();
        QList<int> rows; for(auto* item:selected) rows.append(playlist->row(item));
        std::sort(rows.begin(),rows.end(),std::greater<int>());
        for(int row:rows) delete playlist->takeItem(row);
        if(playlist->count()==0) resetEmpty();
        else if(removesActive) { currentTrack=-1; activate(std::min(oldIndex,playlist->count()-1),false); }
        else if(active) currentTrack=playlist->row(active);
        updateList();
    });
    QObject::connect(clearList,&QPushButton::clicked,[&] { resetEmpty(); playlist->clear(); search->clear(); updateList(); });
    auto* deleteSelection=new QShortcut(QKeySequence(Qt::Key_Backspace),playlist);
    deleteSelection->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(deleteSelection,&QShortcut::activated,remove,&QPushButton::click);
    auto* deleteKey=new QShortcut(QKeySequence(Qt::Key_Delete),playlist);
    deleteKey->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(deleteKey,&QShortcut::activated,remove,&QPushButton::click);
    QObject::connect(seek,&QSlider::sliderReleased,[&] {
        if(nativeMode) {
            const bool resume=sink && sink->state()==QAudio::ActiveState;
            if(sink) sink->stop(); sink.reset(); ++transportGeneration;
            nativeClock.invalidate(); nativePlayed=0; positionBase=native.duration()*seek->value()/1000;
            if(!native.seekMilliseconds(positionBase)) { info->setText("No se pudo buscar en la canción"); return; }
            if(resume) play->click(); else stateLabel->setText("PAUSA · posición seleccionada");
        } else if(compressed && media.isSeekable() && media.duration()>0) media.setPosition(media.duration()*seek->value()/1000);
    });
    QObject::connect(next,&QPushButton::clicked,[&] { activate(currentTrack+1,true); });
    QObject::connect(previous,&QPushButton::clicked,[&] { activate(currentTrack-1,true); });
    auto advance=[&] {
        const int ended=currentTrack; const auto generation=transportGeneration;
        QTimer::singleShot(0,&window,[&,ended,generation] { if(currentTrack==ended && generation==transportGeneration) activate(ended+1,true); });
    };
    QObject::connect(&media,&QMediaPlayer::seekableChanged,[&](bool enabled) { if(!nativeMode) seek->setEnabled(compressed && enabled); });
    QObject::connect(&media,&QMediaPlayer::errorOccurred,[&](QMediaPlayer::Error, const QString& message) {
        if(!compressed) return;
        info->setText("No se pudo reproducir: "+message); play->setEnabled(false);
        pause->setEnabled(false); stop->setEnabled(false);
    });
    QObject::connect(&media,&QMediaPlayer::mediaStatusChanged,[&](QMediaPlayer::MediaStatus status) {
        if(!compressed) return;
        if(status==QMediaPlayer::LoadedMedia) position->setText("Listo para reproducir");
        if(status==QMediaPlayer::EndOfMedia) { stateLabel->setText("FINALIZADO"); pause->setEnabled(false); stop->setEnabled(false); advance(); }
    });
    QObject::connect(play,&QPushButton::clicked,[&] {
        if(playlist->currentRow()>=0 && playlist->currentRow()!=currentTrack) { activate(playlist->currentRow(),true); return; }
        if(nativeMode) {
            if(outputs->currentIndex()<0) { info->setText("No hay salida disponible"); return; }
            if(sink && sink->state()==QAudio::SuspendedState) { nativeClock.start(); sink->resume(); stateLabel->setText("REPRODUCIENDO · motor nativo"); return; }
            if(sink && sink->state()!=QAudio::StoppedState) return;
            if(native.ended()) { native.seekMilliseconds(0); positionBase=0; }
            const auto device=devices.at(outputs->currentIndex()); const auto format=native.format();
            if(!device.isFormatSupported(format)) { info->setText("La salida no admite el PCM original. Elige otra salida; no se remuestrea silenciosamente."); return; }
            exclusiveStatus=exclusive->isChecked()?hogGuard.acquire(device.id()):"Salida exclusiva apagada";
            rateStatus=autoRate->isChecked()?rateGuard.request(device.id(),format.sampleRate()):"Frecuencia automática apagada";
            sink=std::make_unique<QAudioSink>(device,format); sink->setBufferSize(format.bytesForDuration(100000));
            sink->setVolume(volume->value()/100.0); ++transportGeneration;
            const auto generation=transportGeneration;
            auto startNative=[&,generation] {
                if(generation!=transportGeneration || !sink) return;
                nativePlayed=0; nativeClock.start(); sink->start(&native); pause->setEnabled(true); stop->setEnabled(true);
                stateLabel->setText("REPRODUCIENDO · motor nativo"); updateDiagnostics();
            };
            if(autoRate->isChecked()) QTimer::singleShot(250,&window,startNative); else startNative();
            return;
        }
        if(compressed) {
            if(outputs->currentIndex()<0) { info->setText("No hay una salida de audio disponible."); return; }
            mediaOutput.setDevice(devices.at(outputs->currentIndex()));
            ++transportGeneration; stateLabel->setText("REPRODUCIENDO · ruta compartida"); media.play(); pause->setEnabled(true); stop->setEnabled(true); return;
        }
        if(sink && sink->state()==QAudio::SuspendedState) { sink->resume(); stateLabel->setText("REPRODUCIENDO · PCM"); return; }
        if(wave.pcm.empty() || outputs->currentIndex()<0) return;
        halt(); QAudioFormat format; format.setSampleRate(wave.rate); format.setChannelCount(wave.channels);
        format.setSampleFormat(wave.floating?QAudioFormat::Float:(wave.bits==16?QAudioFormat::Int16:QAudioFormat::Int32));
        auto device=devices.at(outputs->currentIndex());
        if(!device.isFormatSupported(format)) { QMessageBox::warning(&window,"Formato no soportado","El dispositivo no admite este formato. No se convierte automáticamente; selecciona otra salida o archivo."); return; }
        buffer.open(QIODevice::ReadOnly); buffer.seek(0); sink=std::make_unique<QAudioSink>(device,format);
        sink->setVolume(volume->value()/100.0); sink->start(&buffer); stateLabel->setText("REPRODUCIENDO · PCM");
        info->setText(QString("PCM enviado: %1 Hz · %2 bits · %3 canales · %4\nEl sistema o driver puede convertirlo antes del DAC.").arg(wave.rate).arg(wave.bits).arg(wave.channels).arg(device.description()));
        pause->setEnabled(true); stop->setEnabled(true);
    });
    QObject::connect(pause,&QPushButton::clicked,[&] { if(compressed) media.pause(); else if(sink) { if(nativeMode && nativeClock.isValid()) {nativePlayed+=nativeClock.elapsed();nativeClock.invalidate();} sink->suspend(); } stateLabel->setText("PAUSA"); });
    QObject::connect(stop,&QPushButton::clicked,[&] { halt(); if(nativeMode) {native.seekMilliseconds(0);positionBase=0;seek->setValue(0);} position->setText("Detenido"); });
    QObject::connect(volume,&QSlider::valueChanged,[&](int v) { volumeLabel->setText(QString("Volumen: %1 %").arg(v)); updateDiagnostics(); mediaOutput.setVolume(v/100.0); if(sink) sink->setVolume(v/100.0); });
    QObject::connect(outputs,qOverload<int>(&QComboBox::currentIndexChanged),[&](int) { halt(); updateDiagnostics(); settings.setValue("output",outputs->currentData()); });
    QMediaDevices monitor;
    QObject::connect(&monitor,&QMediaDevices::audioOutputsChanged,[&] { halt(); refresh(); updateDiagnostics(); });
    QTimer timer; QObject::connect(&timer,&QTimer::timeout,[&] {
        const bool playing=compressed?media.playbackState()==QMediaPlayer::PlayingState:(sink && sink->state()==QAudio::ActiveState);
        const auto milliseconds=nativeMode?positionBase+nativePlayed+(nativeClock.isValid()?nativeClock.elapsed():0):compressed?media.position():(sink?sink->processedUSecs()/1000:0);
        meter->setPeaks(playing?probe.peaks(milliseconds):std::array<float,2>{0,0});
        if(nativeMode) {
            const auto elapsed=milliseconds/1000, total=native.duration()/1000;
            position->setText(QString("%1:%2 / %3:%4").arg(elapsed/60,2,10,QChar('0')).arg(elapsed%60,2,10,QChar('0')).arg(total/60,2,10,QChar('0')).arg(total%60,2,10,QChar('0')));
            if(!seek->isSliderDown() && native.duration()>0) seek->setValue(int(std::min<qint64>(1000,milliseconds*1000/native.duration())));
            if(sink && (sink->error()!=QAudio::NoError || !native.failure().isEmpty())) { info->setText("Error de audio: "+native.failure()); halt(); return; }
            if(sink && sink->state()==QAudio::IdleState && native.ended() && milliseconds>=native.duration()) { halt(); stateLabel->setText("FINALIZADO"); advance(); }
            return;
        }
        if(compressed) {
            if(!seek->isSliderDown() && media.duration()>0) seek->setValue(int(media.position()*1000/media.duration()));
            const auto elapsed=media.position()/1000, total=media.duration()/1000;
            position->setText(QString("%1:%2 / %3:%4").arg(elapsed/60,2,10,QChar('0')).arg(elapsed%60,2,10,QChar('0')).arg(total/60,2,10,QChar('0')).arg(total%60,2,10,QChar('0')));
            return;
        }
        if(!sink) return;
        if(sink->error()!=QAudio::NoError) { info->setText("Error de salida de audio. Revisa el dispositivo y vuelve a iniciar."); halt(); return; }
        const auto elapsed=sink->processedUSecs()/1000000;
        const auto total=wave.pcm.size()/size_t(wave.rate*wave.channels*(wave.bits/8));
        position->setText(QString("%1:%2 / %3:%4").arg(elapsed/60,2,10,QChar('0')).arg(elapsed%60,2,10,QChar('0')).arg(total/60,2,10,QChar('0')).arg(total%60,2,10,QChar('0')));
        if(sink->state()==QAudio::IdleState && buffer.atEnd()) { halt(); advance(); }
    }); timer.start(80);
    QTimer diagnosticTimer; QObject::connect(&diagnosticTimer,&QTimer::timeout,updateDiagnostics); diagnosticTimer.start(1500);
    if(app.arguments().contains("--smoke-playlist")) {
        volume->setValue(0);
        const auto files=app.arguments().mid(app.arguments().indexOf("--smoke-playlist")+1);
        addTracks(files);
        if(playlist->count()!=2) return 2;
        QObject::connect(&timer,&QTimer::timeout,[&] { if(nativeMode && currentTrack==1 && native.ended() && !sink) { qInfo()<<"Native playlist played both tracks"; app.exit(0); } });
        QObject::connect(&media,&QMediaPlayer::mediaStatusChanged,[&](QMediaPlayer::MediaStatus status) {
            if(status==QMediaPlayer::EndOfMedia && currentTrack==1) { qInfo()<<"Playlist played both tracks in sequence"; app.exit(0); }
        });
        QTimer::singleShot(15000,&window,[&] { qCritical()<<"Playlist timeout"; app.exit(1); });
        QTimer::singleShot(0,play,&QPushButton::click);
    }
    if(app.arguments().contains("--smoke-controls")) {
        const int index=app.arguments().indexOf("--smoke-controls");
        addTracks(app.arguments().mid(index+1)); volume->setValue(0);
        QTimer::singleShot(0,play,&QPushButton::click);
        QTimer::singleShot(250,pause,&QPushButton::click);
        QTimer::singleShot(350,&window,[&] {
            if(nativeMode?(!sink || sink->state()!=QAudio::SuspendedState):media.playbackState()!=QMediaPlayer::PausedState) { qCritical()<<"pause"<<media.playbackState(); app.exit(1); return; }
            volume->setValue(24); mute->click();
            if(volume->value()!=0) { app.exit(1); return; }
            mute->click(); if(volume->value()!=24) { app.exit(1); return; }
            volume->setValue(0);
            if(nativeMode || media.isSeekable()) {
                seek->setValue(500); seek->sliderReleased();
            } else qInfo()<<"Seeking unsupported by backend; control disabled";
            play->click();
            QTimer::singleShot(100,&window,[&] {
                if(nativeMode?positionBase<native.duration()/3:(media.isSeekable() && media.position()<media.duration()/3)) {
                    qCritical()<<"seek position"<<positionBase<<native.duration(); app.exit(1); return;
                }
                stop->click(); remove->click();
                QTimer::singleShot(100,&window,[&] {
                    if((nativeMode?bool(sink):media.playbackState()!=QMediaPlayer::StoppedState) || playlist->count()!=1) {
                        qCritical()<<"stop/remove"; app.exit(1);
                    } else { qInfo()<<"Pause, mute restore, stop, removal and seek capability handling verified"; app.exit(0); }
                });
            });
        });
        QTimer::singleShot(5000,&window,[&] { app.exit(1); });
    }
    if(app.arguments().contains("--smoke-catalog")) {
        const int index=app.arguments().indexOf("--smoke-catalog"); addTracks(app.arguments().mid(index+1));
        if(playlist->count()!=3 || currentInfo.cover.isNull() || currentInfo.composer.isEmpty()) return 20;
        auto visible=[&] { int count=0; for(int i=0;i<playlist->count();++i) if(!playlist->item(i)->isHidden()) ++count; return count; };
        groupBy->setCurrentIndex(1); if(albumShelf->count()!=2) return 21;
        const auto first=catalog.value(playlist->item(0)->data(Qt::UserRole).toString());
        groupValue->setCurrentIndex(groupValue->findData(first.albumKey())); if(visible()!=2) return 22;
        groupBy->setCurrentIndex(2); groupValue->setCurrentIndex(groupValue->findData(first.artist)); if(visible()!=2) return 23;
        groupBy->setCurrentIndex(3); groupValue->setCurrentIndex(groupValue->findData(first.composer)); if(visible()!=2) return 24;
        search->setText("Sesión"); if(visible()!=2) return 25;
        themes->setCurrentIndex(4); if(!window.styleSheet().contains(coverAccent(currentInfo.cover).name())) return 26;
        clearList->click(); if(albumShelf->count()!=0 || !currentInfo.cover.isNull()) return 27;
        qInfo()<<"Album grouping, artist/composer filters, cover, Unicode search and NeoDAC verified";
        QTimer::singleShot(0,&window,[&] { app.exit(0); });
    }
    if(app.arguments().contains("--smoke-library")) {
        const int index=app.arguments().indexOf("--smoke-library"); addTracks(app.arguments().mid(index+1));
        if(playlist->count()!=3) return 2;
        activate(1,false); auto* active=playlist->item(1);
        playlist->clearSelection(); playlist->item(0)->setSelected(true); playlist->item(2)->setSelected(true);
        remove->click();
        if(playlist->count()!=1 || currentTrack!=0 || playlist->item(0)!=active) return 3;
        themes->setCurrentIndex(1); themes->setCurrentIndex(3); themes->setCurrentIndex(2);
        clearList->click();
        if(playlist->count()!=0 || currentTrack!=-1 || play->isEnabled() || seek->isEnabled()) return 4;
        addTracks(app.arguments().mid(index+1)); playlist->selectAll(); remove->click();
        if(playlist->count()!=0 || currentTrack!=-1) return 5;
        QStringList many; for(int n=0;n<20;++n) many.append(app.arguments().mid(index+1));
        window.onFiles(many); if(playlist->count()!=60) return 6;
        playlist->selectAll(); search->setText("no-match-for-test");
        if(!playlist->selectedItems().isEmpty()) return 7;
        clearList->click();
        qInfo()<<"Multiple removal, active track preservation, clear, re-add and themes verified";
        QTimer::singleShot(0,&window,[&] { app.exit(0); });
    }
    if(app.arguments().contains("--search-cover")) {
        const int index=app.arguments().indexOf("--search-cover");
        const QString term=app.arguments().mid(index+1).join(" ");
        const auto candidates=searchItunesCovers(network,term);
        if(candidates.isEmpty()) { qInfo()<<"Sin resultados de iTunes para"<<term; return 3; }
        for(const auto& candidate:candidates) qInfo().noquote()<<candidate.collection<<"|"<<candidate.artist<<"|"<<candidate.date<<"|"<<hiResArtwork(candidate.artwork,600);
        return 0;
    }
    if(app.arguments().contains("--render-analysis")) {
        const int index=app.arguments().indexOf("--render-analysis"); if(app.arguments().size()<index+3) return 2;
        QTimer::singleShot(0,&window,[&,index]{showSpectralAnalysis(&window,app.arguments().at(index+1),app.arguments().at(index+2));});
    }
    if(app.arguments().contains("--render-preview")) {
        const int index=app.arguments().indexOf("--render-preview");
        if(app.arguments().size()<index+3) return 2;
        addTracks({app.arguments().at(index+1)});
        if(app.arguments().contains("--albums")) groupBy->setCurrentIndex(1);

        QTimer::singleShot(600,&window,[&,index] {
            meter->setPeaks(probe.peaks(100)); updateDiagnostics();
            const bool saved=window.grab().save(app.arguments().at(index+2)); app.exit(saved?0:1);
        });
    }
    const bool testRun=app.arguments().contains("--render-analysis") || app.arguments().contains("--smoke-catalog") || app.arguments().contains("--smoke-library") || app.arguments().contains("--smoke-controls") || app.arguments().contains("--render-preview") || app.arguments().contains("--smoke-playlist");
    if(!testRun) addTracks(settings.value("playlist").toStringList());
    auto* shortcut=new QShortcut(QKeySequence(Qt::Key_Space),playlist);
    shortcut->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(shortcut,&QShortcut::activated,[&] {
        const bool playing=compressed?media.playbackState()==QMediaPlayer::PlayingState:(sink && sink->state()==QAudio::ActiveState);
        if(playing) pause->click(); else play->click();
    });
    const QScreen* targetScreen=window.screen()?window.screen():QApplication::primaryScreen();
    if(targetScreen) {
        const QRect available=targetScreen->availableGeometry();
        window.resize(std::min(760,std::max(320,available.width()-40)),std::min(910,std::max(360,available.height()-48)));
        window.move(available.center()-QPoint(window.width()/2,window.height()/2));
    }
    window.show(); const int result=app.exec();
    if(!testRun) { settings.setValue("theme",themes->currentIndex()); QStringList paths; for(int i=0;i<playlist->count();++i) paths<<playlist->item(i)->data(Qt::UserRole).toString(); settings.setValue("playlist",paths); }
    halt(); return result;
}
