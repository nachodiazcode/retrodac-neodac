#include "spectral_dialog.h"
#include "spectral.h"
#include <QApplication>
#include <QScreen>
#include <QDialog>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QPainter>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTextEdit>
#include <QFileDialog>
#include <QFileInfo>
#include <QSaveFile>
#include <QTimer>
#include <QDebug>
namespace {
class SpectrumPlot : public QWidget {
public:
    SpectralResult result;
    explicit SpectrumPlot(QWidget* parent):QWidget(parent){setMinimumSize(460,260);setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);}
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.fillRect(rect(),QColor("#10141b"));p.setPen(QColor("#cdd8e8"));
        const QRect area(58,15,width()-125,height()-55);
        if(result.spectrogram.isNull()){p.drawText(rect(),Qt::AlignCenter,"Espectrograma pendiente");return;}
        p.drawImage(area,result.spectrogram);p.drawRect(area);
        for(int i=0;i<=4;++i) {
            const int y=area.bottom()-i*area.height()/4;
            p.drawText(QRect(0,y-10,52,20),Qt::AlignRight|Qt::AlignVCenter,QString::number(result.sampleRate/2000*i/4, 'f',1)+" kHz");
            const int x=area.left()+i*area.width()/4;
            p.drawText(QRect(x-28,area.bottom()+7,56,20),Qt::AlignCenter,QString::number(result.duration*i/4,'f',1)+" s");
        }
        for(int y=0;y<area.height();++y) {
            const double t=1.0-double(y)/area.height();
            const QColor c=QColor::fromRgb(spectralColor(-120+120*t));
            p.setPen(c);p.drawLine(area.right()+12,area.top()+y,area.right()+21,area.top()+y);
        }
        p.setPen(QColor("#cdd8e8"));p.drawText(area.right()+26,area.top()+10,"0");p.drawText(area.right()+26,area.center().y(),"−60");p.drawText(area.right()+26,area.bottom(),"−120");
        p.drawText(QRect(area.right()+32,area.bottom()+7,35,20),Qt::AlignLeft|Qt::AlignVCenter,"dBFS");
        if(result.cutoffHz>0){p.setPen(QPen(QColor("#ffdf78"),1,Qt::DashLine));const int y=area.bottom()-int(result.cutoffHz/(result.sampleRate/2)*area.height());p.drawLine(area.left(),y,area.right(),y);}
    }
};
}
void showSpectralAnalysis(QWidget* parent,const QString& path,const QString& preview) {
    auto* dialog=new QDialog(parent);dialog->setAttribute(Qt::WA_DeleteOnClose);dialog->setWindowTitle("RetroDAC 0.15 · Análisis de fuente");dialog->resize(880,780);
    dialog->setStyleSheet("QDialog{background:#161b24;color:#e2e9f1;} QLabel{color:#e2e9f1;background:transparent;} QPushButton{background:#2d3e52;color:#e2e9f1;border:1px solid #536a86;border-radius:6px;padding:9px;} QTextEdit{background:#10141b;color:#d4deeb;border:1px solid #35455a;}");
    auto* layout=new QVBoxLayout(dialog);
    auto* title=new QLabel("Analizando: "+QFileInfo(path).fileName());title->setTextFormat(Qt::PlainText);title->setWordWrap(true);title->setStyleSheet("font-size:17px;font-weight:bold;");layout->addWidget(title);
    auto* note=new QLabel("Análisis local por segmentos · busca indicios de ancho de banda limitado · no certifica un FLAC original");note->setWordWrap(true);layout->addWidget(note);
    auto* plot=new SpectrumPlot(dialog);layout->addWidget(plot,3);
    auto* text=new QTextEdit;text->setReadOnly(true);text->setPlainText("Leyendo el PCM a la frecuencia original… Puedes cerrar esta ventana para cancelar. La reproducción continúa.");layout->addWidget(text,2);
    auto* row=new QHBoxLayout;auto* saveText=new QPushButton("Guardar informe");auto* saveImage=new QPushButton("Guardar espectrograma");auto* close=new QPushButton("Cancelar");
    saveText->setEnabled(false);saveImage->setEnabled(false);row->addWidget(saveText);row->addWidget(saveImage);row->addStretch();row->addWidget(close);layout->addLayout(row);
    QObject::connect(close,&QPushButton::clicked,dialog,&QDialog::close);
    auto flag=std::make_shared<std::atomic_bool>(false);
    QObject::connect(dialog,&QObject::destroyed,[flag]{flag->store(true);});
    QObject::connect(qApp,&QApplication::aboutToQuit,dialog,[flag]{flag->store(true);});
    auto* watcher=new QFutureWatcher<SpectralResult>(dialog);
    QObject::connect(watcher,&QFutureWatcher<SpectralResult>::finished,dialog,[=] {
        const auto result=watcher->result();
        if(result.cancelled)return;
        plot->result=result;plot->update();close->setText("Cerrar");
        title->setText(result.error.isEmpty()?result.verdict+" · "+QFileInfo(path).fileName():"No se pudo analizar el archivo");text->setPlainText(result.error.isEmpty()?result.report:result.error);
        saveText->setEnabled(result.error.isEmpty());saveImage->setEnabled(!result.spectrogram.isNull());
        if(!preview.isEmpty()) QTimer::singleShot(200,dialog,[=]{const bool ok=result.error.isEmpty() && dialog->grab().save(preview);qInfo()<<"Spectral dialog preview:"<<ok;qApp->exit(ok?0:1);});
    });
    QObject::connect(saveText,&QPushButton::clicked,dialog,[=] {
        const auto target=QFileDialog::getSaveFileName(dialog,"Guardar informe de fuente","RetroDAC-analisis.txt","Texto (*.txt)");if(target.isEmpty())return;
        QSaveFile f(target);if(!f.open(QIODevice::WriteOnly) || f.write(plot->result.report.toUtf8())<0 || !f.commit())text->append("No se pudo guardar el informe.");
    });
    QObject::connect(saveImage,&QPushButton::clicked,dialog,[=] {
        const auto target=QFileDialog::getSaveFileName(dialog,"Guardar espectrograma","RetroDAC-espectrograma.png","PNG (*.png)");if(!target.isEmpty() && !plot->grab().save(target))text->append("No se pudo guardar la imagen.");
    });
    if(auto* screen=parent?parent->screen():QGuiApplication::primaryScreen()) {
        const QRect available=screen->availableGeometry();
        dialog->resize(std::min(880,available.width()-40),std::min(780,available.height()-60));
        dialog->move(available.center()-QPoint(dialog->width()/2,dialog->height()/2));
    }
    dialog->show();watcher->setFuture(QtConcurrent::run([path,flag]{return analyzeSpectrum(path,flag);}));
}
