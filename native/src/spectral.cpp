#include "spectral.h"
#include <QFile>
#include <QFileInfo>
#include <QColor>
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>
#ifdef __APPLE__
#include <AudioToolbox/AudioToolbox.h>
#endif
namespace {
constexpr int fftSize=8192, maxWindows=160;
constexpr double pi=3.14159265358979323846;
void fft(std::vector<std::complex<double>>& x) {
    for(int i=1,j=0;i<fftSize;++i) {
        int bit=fftSize>>1; for(;j&bit;bit>>=1) j^=bit; j^=bit;
        if(i<j) std::swap(x[i],x[j]);
    }
    for(int len=2;len<=fftSize;len<<=1) {
        const auto root=std::polar(1.0,-2*pi/len);
        for(int i=0;i<fftSize;i+=len) {
            std::complex<double> w(1,0);
            for(int j=0;j<len/2;++j) { const auto a=x[i+j],b=x[i+j+len/2]*w; x[i+j]=a+b;x[i+j+len/2]=a-b;w*=root; }
        }
    }
}
double db(double power) {return 10*std::log10(std::max(power,1e-16));}
QRgb color(double level) {
    const double t=std::clamp((level+120)/120,0.0,1.0);
    const QColor stops[]{QColor("#030508"),QColor("#291063"),QColor("#1747ec"),QColor("#09b9ca"),QColor("#84dc24"),QColor("#ffe845"),QColor("#ff491c")};
    const double position=t*6; const int a=std::min(5,int(position)); const double f=position-a;
    return QColor(int(stops[a].red()*(1-f)+stops[a+1].red()*f),int(stops[a].green()*(1-f)+stops[a+1].green()*f),int(stops[a].blue()*(1-f)+stops[a+1].blue()*f)).rgb();
}
}
QRgb spectralColor(double dbfs) {return color(dbfs);}
SpectralResult analyzeSpectrum(const QString& path,const std::shared_ptr<std::atomic_bool>& cancel) {
    SpectralResult r; r.path=path;
#ifndef __APPLE__
    r.error="El analizador de esta versión requiere macOS."; return r;
#else
    if(cancel && cancel->load()) {r.cancelled=true;return r;}
    struct Reader { ExtAudioFileRef file=nullptr; ~Reader(){if(file)ExtAudioFileDispose(file);} } reader;
    const auto bytes=path.toUtf8(); const auto url=CFURLCreateFromFileSystemRepresentation(nullptr,reinterpret_cast<const UInt8*>(bytes.constData()),bytes.size(),false);
    if(!url) {r.error="Ruta de archivo inválida.";return r;}
    const auto opened=ExtAudioFileOpenURL(url,&reader.file); CFRelease(url);
    if(opened!=noErr) {r.error="No se pudo decodificar el archivo de audio.";return r;}
    AudioStreamBasicDescription original{}; UInt32 size=sizeof(original); SInt64 total=0;
    if(ExtAudioFileGetProperty(reader.file,kExtAudioFileProperty_FileDataFormat,&size,&original)!=noErr) {r.error="No se pudo leer el formato original.";return r;}
    size=sizeof(total);
    if(ExtAudioFileGetProperty(reader.file,kExtAudioFileProperty_FileLengthFrames,&size,&total)!=noErr || total<=0) {r.error="El archivo no contiene audio analizable.";return r;}
    r.sampleRate=original.mSampleRate;r.channels=original.mChannelsPerFrame;r.bits=original.mBitsPerChannel;
    if(!std::isfinite(r.sampleRate) || r.sampleRate<8000 || r.sampleRate>384000 || r.channels<1 || r.channels>8) {r.error="Frecuencia o número de canales fuera del rango admitido.";return r;}
    r.duration=total/r.sampleRate;
    r.isFlac=original.mFormatID==kAudioFormatFLAC;
    r.codec=r.isFlac?"FLAC (códec sin pérdida)":original.mFormatID==kAudioFormatMPEGLayer3?"MP3 (códec con pérdida)":original.mFormatID==kAudioFormatLinearPCM?"PCM":original.mFormatID==kAudioFormatAppleLossless?"ALAC (códec sin pérdida)":original.mFormatID==kAudioFormatMPEG4AAC?"AAC (códec con pérdida)":"Otro códec";
    // STREAMINFO describes the encoded PCM depth, not the float decoder output.
    if(r.isFlac && !r.bits) {
        QFile f(path); if(f.open(QIODevice::ReadOnly)) {const auto h=f.read(42);if(h.size()==42 && h.left(4)=="fLaC" && (quint8(h[4])&127)==0 && quint8(h[7])==34) {quint64 packed=0;for(int i=18;i<26;++i)packed=(packed<<8)|quint8(h[i]);r.bits=int((packed>>36)&31)+1;}}
    }
    AudioStreamBasicDescription client{};client.mSampleRate=r.sampleRate;client.mFormatID=kAudioFormatLinearPCM;client.mFormatFlags=kAudioFormatFlagsNativeFloatPacked;client.mChannelsPerFrame=r.channels;client.mBitsPerChannel=32;client.mFramesPerPacket=1;client.mBytesPerFrame=4*r.channels;client.mBytesPerPacket=client.mBytesPerFrame;
    if(ExtAudioFileSetProperty(reader.file,kExtAudioFileProperty_ClientDataFormat,sizeof(client),&client)!=noErr) {r.error="No se pudo obtener PCM a la frecuencia original.";return r;}
    const int count=int(std::min<SInt64>(maxWindows,std::max<SInt64>(1,total/fftSize)));
    const int bins=fftSize/2+1; const double binHz=r.sampleRate/fftSize;
    std::vector<double> hann(fftSize); double sum=0;
    for(int i=0;i<fftSize;++i){hann[i]=0.5-0.5*std::cos(2*pi*i/(fftSize-1));sum+=hann[i];}
    std::vector<float> samples(fftSize*r.channels);std::vector<std::complex<double>> data(fftSize);
    std::vector<std::vector<double>> spectra;std::vector<bool> active;
    std::vector<double> average(bins,0);
    for(int column=0;column<count;++column) {
        if(cancel && cancel->load()) {r.cancelled=true;return r;}
        const SInt64 offset=count==1?0:SInt64((total-std::min<SInt64>(total,fftSize))*double(column)/(count-1));
        if(ExtAudioFileSeek(reader.file,offset)!=noErr) {r.error="Error al buscar un segmento del archivo.";return r;}
        UInt32 frames=fftSize;AudioBufferList list{};list.mNumberBuffers=1;list.mBuffers[0]={UInt32(r.channels),UInt32(samples.size()*sizeof(float)),samples.data()};
        if(ExtAudioFileRead(reader.file,&frames,&list)!=noErr || frames==0) {r.error="Error de decodificación durante el análisis; no se emite un resultado.";return r;}
        std::vector<double> power(bins,0);double rms=0;
        for(int ch=0;ch<r.channels;++ch) {
            for(int i=0;i<fftSize;++i) {const double sample=i<int(frames)?samples[i*r.channels+ch]:0;if(!std::isfinite(sample)){r.error="PCM inválido en el archivo.";return r;}rms+=sample*sample;data[i]=sample*hann[i];}
            fft(data);
            // Average channel powers: opposite-phase stereo must not cancel.
            for(int k=0;k<bins;++k)power[k]+=std::norm(data[k])*((k==0 || k==bins-1)?1:4)/(sum*sum*r.channels);
        }
        const bool audible=db(rms/(frames*r.channels))>-60;
        if(audible) {++r.activeWindows;for(int k=0;k<bins;++k)average[k]+=power[k];}
        spectra.push_back(std::move(power));active.push_back(audible);r.sampledSeconds+=frames/r.sampleRate;
    }
    r.windows=count;
    for(auto& p:average)p/=std::max(1,r.activeWindows);
    auto band=[&](const std::vector<double>& p,double low,double high) {
        const int a=std::clamp(int(std::ceil(low/binHz)),1,bins-1),b=std::clamp(int(std::floor(high/binHz)),a,bins-1);
        double totalPower=0;for(int k=a;k<=b;++k)totalPower+=p[k];return totalPower/(b-a+1);
    };
    // A sharp, persistent edge is evidence of bandwidth limitation, not proof of codec history.
    double best=0;int persistent=0;
    if(r.activeWindows>=8 && r.duration>=2 && r.sampleRate>=40000) {
        const double floor=band(average,1000,10000);
        for(double hz=12000;hz<=std::min(20500.0,r.sampleRate/2-1800);hz+=100) {
            const double lower=band(average,hz-1000,hz-150),upper=band(average,hz+150,hz+1150);
            const double drop=db(lower)-db(upper),tail=db(lower)-db(band(average,hz+150,r.sampleRate/2-100));
            if(drop<25 || tail<22 || db(lower)<-100 || db(lower)<db(floor)-40)continue;
            int votes=0;for(int i=0;i<count;++i)if(active[i]) {
                const double l=band(spectra[i],hz-1000,hz-150),u=band(spectra[i],hz+150,hz+1150);
                if(db(l)>-105 && db(l)-db(u)>=20)++votes;
            }
            if(votes*1.0/r.activeWindows>=0.7 && drop>best){best=drop;r.cutoffHz=hz;r.dropDb=drop;persistent=votes;}
        }
    }
    if(original.mFormatID==kAudioFormatMPEGLayer3 || original.mFormatID==kAudioFormatMPEG4AAC) r.verdict="Formato con pérdida detectado";
    else if(r.cutoffHz>0) r.verdict="Corte espectral marcado detectado";
    else if(r.activeWindows<8 || r.duration<2 || r.sampleRate<40000 || db(band(average,12000,r.sampleRate/2-100))<-100) r.verdict="Análisis no concluyente";
    else r.verdict="Sin corte espectral marcado detectado";
    r.spectrogram=QImage(count,384,QImage::Format_RGB32);
    for(int x=0;x<count;++x)for(int y=0;y<384;++y) {
        const int a=(383-y)*(bins-1)/384,b=std::min(bins-1,(384-y)*(bins-1)/384);
        double peak=0;for(int k=a;k<=b;++k)peak=std::max(peak,spectra[x][k]);r.spectrogram.setPixel(x,y,color(db(peak)));
    }
    QString cutoff=r.cutoffHz>0?QString("Corte aproximado: %1 kHz · caída local: %2 dB\nPresente en %3 de %4 ventanas activas. Compatible con filtrado o una fuente con pérdida; también puede venir del máster.").arg(r.cutoffHz/1000,0,'f',1).arg(r.dropDb,0,'f',1).arg(persistent).arg(r.activeWindows):"No se identificó un corte persistente con el criterio utilizado. Esto no certifica un origen sin pérdida.";
    if(r.verdict=="Análisis no concluyente") cutoff="No hay suficiente señal de alta frecuencia, duración o frecuencia de muestreo para evaluar el criterio. No se puede inferir la procedencia de este archivo.";
    const QString depth=r.bits?QString::number(r.bits)+" bits originales":"Profundidad original no informada";
    r.report=QString("%1\n\nArchivo: %2\nCódec leído del archivo: %3\n%4 Hz · %5 · %6 canales\nDuración: %7 s · PCM muestreado: %8 s\n%9 ventanas distribuidas en el archivo; %10 activas\n\n%11\n\nMétodo: FFT de 8192 muestras, ventana Hann, potencia por canal sin mezclar fases. Hasta 160 segmentos a la frecuencia original. Ventanas activas: RMS > −60 dBFS. Corte: caída ≥25 dB entre bandas adyacentes y persistencia ≥70 %% entre 12 y 20,5 kHz.\n\nEl FLAC conserva sin pérdida lo que se codificó, incluso si la fuente ya era MP3. Ni un espectrograma ni la extensión prueban la procedencia. Un máster filtrado, una grabación antigua o ruido añadido pueden confundir el análisis. No es una puntuación de calidad audible ni una prueba completa de integridad FLAC/MD5. No modifica el archivo ni el audio reproducido.\n\nReferencia: https://www.xiph.org/flac/faq.html").arg(r.verdict,QFileInfo(path).fileName(),r.codec).arg(r.sampleRate,0,'f',0).arg(depth).arg(r.channels).arg(r.duration,0,'f',1).arg(r.sampledSeconds,0,'f',1).arg(r.windows).arg(r.activeWindows).arg(cutoff);
    r.report.replace("70 %%","70 %");return r;
#endif
}
