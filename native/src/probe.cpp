#include "probe.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <QFile>
#ifdef __APPLE__
#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
struct AudioProbe::Impl { ExtAudioFileRef file=nullptr; double rate=0; unsigned channels=0; ~Impl(){if(file) ExtAudioFileDispose(file);} };
#else
struct AudioProbe::Impl {};
#endif
AudioProbe::AudioProbe():impl(std::make_unique<Impl>()){}
AudioProbe::~AudioProbe()=default;
void AudioProbe::open(const QString& path) {
    impl=std::make_unique<Impl>(); source="Formato original no disponible";
#ifdef __APPLE__
    if(path.isEmpty()) return;
    auto bytes=path.toUtf8(); auto url=CFURLCreateFromFileSystemRepresentation(nullptr,reinterpret_cast<const UInt8*>(bytes.constData()),bytes.size(),false);
    if(!url) return;
    const auto result=ExtAudioFileOpenURL(url,&impl->file); CFRelease(url); if(result!=noErr) return;
    AudioStreamBasicDescription original{}; UInt32 size=sizeof(original);
    if(ExtAudioFileGetProperty(impl->file,kExtAudioFileProperty_FileDataFormat,&size,&original)!=noErr) return;
    impl->rate=original.mSampleRate; impl->channels=original.mChannelsPerFrame;
    if(!original.mBitsPerChannel && path.endsWith(".flac",Qt::CaseInsensitive)) {
        QFile file(path);
        if(file.open(QIODevice::ReadOnly)) {
            const auto header=file.read(42);
            if(header.size()==42 && header.left(4)=="fLaC" && (static_cast<unsigned char>(header[4])&127)==0 && static_cast<unsigned char>(header[7])==34) {
                quint64 packed=0; for(int i=18;i<26;++i) packed=(packed<<8)|static_cast<unsigned char>(header[i]);
                original.mBitsPerChannel=((packed>>36)&31)+1;
            }
        }
    }
    source=QString("Archivo: %1 Hz · %2 canales · %3").arg(original.mSampleRate,0,'f',0).arg(original.mChannelsPerFrame).arg(original.mBitsPerChannel?QString::number(original.mBitsPerChannel)+" bits originales":"profundidad original no informada");
    if(!impl->rate || impl->channels<1 || impl->channels>8) return;
    AudioStreamBasicDescription client{}; client.mSampleRate=impl->rate; client.mFormatID=kAudioFormatLinearPCM;
    client.mFormatFlags=kAudioFormatFlagsNativeFloatPacked; client.mChannelsPerFrame=impl->channels;
    client.mBitsPerChannel=32; client.mFramesPerPacket=1; client.mBytesPerFrame=4*impl->channels; client.mBytesPerPacket=client.mBytesPerFrame;
    if(ExtAudioFileSetProperty(impl->file,kExtAudioFileProperty_ClientDataFormat,sizeof(client),&client)!=noErr) { ExtAudioFileDispose(impl->file); impl->file=nullptr; }
#else
    Q_UNUSED(path);
#endif
}
bool AudioProbe::available() const {
#ifdef __APPLE__
    return impl->file && impl->rate>0 && impl->channels>=1 && impl->channels<=8;
#else
    return false;
#endif
}
std::array<float,2> AudioProbe::peaks(qint64 milliseconds) {
    std::array<float,2> out{};
#ifdef __APPLE__
    if(!available() || ExtAudioFileSeek(impl->file,SInt64(milliseconds*impl->rate/1000))!=noErr) return out;
    float samples[1024*8]{}; UInt32 frames=1024;
    AudioBufferList list{}; list.mNumberBuffers=1; list.mBuffers[0]={impl->channels,sizeof(samples),samples};
    if(ExtAudioFileRead(impl->file,&frames,&list)!=noErr) return out;
    for(UInt32 i=0;i<frames;++i) for(unsigned ch=0;ch<2;++ch) {
        const auto sample=samples[i*impl->channels+std::min(ch,impl->channels-1)];
        if(std::isfinite(sample)) out[ch]=std::max(out[ch],std::abs(sample));
    }
#else
    Q_UNUSED(milliseconds);
#endif
    return out;
}
QString AudioProbe::device(const QByteArray& uid) {
#ifdef __APPLE__
    auto value=CFStringCreateWithBytes(nullptr,reinterpret_cast<const UInt8*>(uid.constData()),uid.size(),kCFStringEncodingUTF8,false);
    AudioDeviceID device=0; UInt32 size=sizeof(device);
    AudioObjectPropertyAddress address{kAudioHardwarePropertyTranslateUIDToDevice,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    const auto result=AudioObjectGetPropertyData(kAudioObjectSystemObject,&address,sizeof(value),&value,&size,&device); CFRelease(value);
    if(result!=noErr || device==kAudioObjectUnknown) {
        bool numeric=false; const auto candidate=uid.toUInt(&numeric);
        if(numeric) device=candidate;
        else if(uid.size()==sizeof(AudioDeviceID) && uid.contains(char(0))) std::memcpy(&device,uid.constData(),sizeof(device));
    }
    address={kAudioDevicePropertyNominalSampleRate,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    if(device!=kAudioObjectUnknown && AudioObjectHasProperty(device,&address)) {
        Float64 rate=0; size=sizeof(rate); address={kAudioDevicePropertyNominalSampleRate,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
        if(AudioObjectGetPropertyData(device,&address,0,nullptr,&size,&rate)==noErr) return QString("Core Audio: frecuencia nominal actual %1 Hz").arg(rate,0,'f',0);
    }
#else
    Q_UNUSED(uid);
#endif
    return "Frecuencia actual del dispositivo: no verificada";
}
