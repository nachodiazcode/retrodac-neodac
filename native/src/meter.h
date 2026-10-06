#pragma once
#include <QWidget>
#include <QPainter>
#include <array>
#include <cmath>
class LevelMeter : public QWidget {
    std::array<float,2> values{};
    QColor accent{"#78f2aa"};
public:
    LevelMeter(){setMinimumHeight(70);}
    void setAccent(QColor color){accent=color; update();}
    void setPeaks(std::array<float,2> peaks){values=peaks; update();}
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this); p.fillRect(rect(),QColor("#091315"));
        for(int ch=0;ch<2;++ch) {
            p.setPen(QColor("#91a8aa")); p.drawText(8,22+ch*28,ch?"R":"L");
            const double db=values[ch]>0?20*std::log10(values[ch]):-60;
            const int lit=std::clamp(int((db+60)/60*36),0,36);
            const double step=(width()-110)/36.0;
            for(int i=0;i<36;++i) p.fillRect(QRectF(30+i*step,9+ch*28,step-2,16),i<lit?(i>32?QColor("#ff6c65"):i>26?QColor("#ffcb6a"):accent):QColor("#17302c"));
            p.setPen(QColor("#b6d6c8")); p.drawText(width()-72,22+ch*28,values[ch]>0?QString::number(db,'f',1)+" dB":"−∞ dB");
        }
    }
};
