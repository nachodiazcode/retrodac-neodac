#include "native_stream.h"
#include <QMutexLocker>
#include <algorithm>
#include <thread>
#include <vector>
#include <cstring>
#include <climits>
#include <QWaitCondition>
#include <QMetaObject>
#ifdef __APPLE__
#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <unistd.h>
#endif
struct NativeStream::Impl {
    QAudioFormat format; qint64 frames=0; bool eof=false,stop=false;
    QString error; std::vector<char> ring; size_t head=0,count=0;
    std::thread worker; QWaitCondition changed; quint64 starvations=0;
#ifdef __APPLE__
    ExtAudioFileRef file=nullptr;
    ~Impl(){ if(file) ExtAudioFileDispose(file); }
#endif
};
NativeStream::NativeStream():impl(std::make_unique<Impl>()){}
NativeStream::~NativeStream(){stopWorker();}
bool NativeStream::load(const QString& path) {
    stopWorker(); QMutexLocker lock(&mutex); close(); impl=std::make_unique<Impl>();
#ifdef __APPLE__
    const auto bytes=path.toUtf8(); auto url=CFURLCreateFromFileSystemRepresentation(nullptr,reinterpret_cast<const UInt8*>(bytes.constData()),bytes.size(),false);
    const auto result=ExtAudioFileOpenURL(url,&impl->file); CFRelease(url);
    auto fail=[&](const QString& message){ impl->error=message; return false; };
    if(result!=noErr) return fail(QString("No se pudo decodificar el archivo (%1)").arg(result));
    AudioStreamBasicDescription original{}; UInt32 size=sizeof(original);
    if(ExtAudioFileGetProperty(impl->file,kExtAudioFileProperty_FileDataFormat,&size,&original)!=noErr) return fail("No se pudo leer el formato");
    if(original.mSampleRate<8000 || original.mSampleRate>768000 || original.mChannelsPerFrame<1 || original.mChannelsPerFrame>8) return fail("Formato fuera de límites");
    const bool integer32=original.mFormatID==kAudioFormatLinearPCM && original.mBitsPerChannel==32 && !(original.mFormatFlags & kAudioFormatFlagIsFloat);
    impl->format.setSampleRate(int(original.mSampleRate)); impl->format.setChannelCount(original.mChannelsPerFrame); impl->format.setSampleFormat(integer32?QAudioFormat::Int32:QAudioFormat::Float);
    AudioStreamBasicDescription client{}; client.mSampleRate=original.mSampleRate; client.mFormatID=kAudioFormatLinearPCM; client.mFormatFlags=integer32?(kAudioFormatFlagIsSignedInteger|kAudioFormatFlagIsPacked|kAudioFormatFlagsNativeEndian):kAudioFormatFlagsNativeFloatPacked;
    client.mChannelsPerFrame=original.mChannelsPerFrame; client.mBitsPerChannel=32; client.mFramesPerPacket=1; client.mBytesPerFrame=4*client.mChannelsPerFrame; client.mBytesPerPacket=client.mBytesPerFrame;
    const auto converted=ExtAudioFileSetProperty(impl->file,kExtAudioFileProperty_ClientDataFormat,sizeof(client),&client);
    if(converted!=noErr) return fail(QString("No se pudo configurar PCM float (%1)").arg(converted));
    size=sizeof(impl->frames);
    if(ExtAudioFileGetProperty(impl->file,kExtAudioFileProperty_FileLengthFrames,&size,&impl->frames)!=noErr || impl->frames<=0) return fail("Duración no disponible");
    const auto frameBytes=impl->format.bytesPerFrame();
    const auto capacity=std::min<qint64>(qint64(impl->format.sampleRate())*frameBytes*2,8*1024*1024);
    impl->ring.resize(size_t(capacity/frameBytes*frameBytes));
    if(!QIODevice::open(QIODevice::ReadOnly|QIODevice::Unbuffered)) return false;
    lock.unlock(); startWorker(); waitForReadyRead(1500); return failure().isEmpty();
#else
    impl->error="Motor nativo disponible solo en macOS"; Q_UNUSED(path); return false;
#endif
}
QAudioFormat NativeStream::format() const { QMutexLocker lock(&mutex); return impl->format; }
qint64 NativeStream::duration() const {
    QMutexLocker lock(&mutex);
#ifdef __APPLE__
    return impl->format.sampleRate()>0?impl->frames*1000/impl->format.sampleRate():0;
#else
    return 0;
#endif
}
bool NativeStream::ended() const { QMutexLocker lock(&mutex); return impl->eof && impl->count==0; }
QString NativeStream::failure() const { QMutexLocker lock(&mutex); return impl->error; }
qint64 NativeStream::bytesAvailable() const { QMutexLocker lock(&mutex); return qint64(impl->count); }
bool NativeStream::seekMilliseconds(qint64 milliseconds) {
    stopWorker(); QMutexLocker lock(&mutex);
#ifdef __APPLE__
    const SInt64 frame=std::clamp<SInt64>(milliseconds*impl->format.sampleRate()/1000,0,impl->frames);
    if(!impl->file || ExtAudioFileSeek(impl->file,frame)!=noErr) return false;
    impl->eof=false; impl->error.clear(); impl->head=0; impl->count=0; impl->stop=false;
    lock.unlock(); startWorker(); waitForReadyRead(1500); return failure().isEmpty();
#else
    Q_UNUSED(milliseconds); return false;
#endif
}
void NativeStream::stopWorker() {
    { QMutexLocker lock(&mutex); impl->stop=true; impl->changed.wakeAll(); }
    if(impl->worker.joinable()) impl->worker.join();
}
void NativeStream::startWorker() {
#ifdef __APPLE__
    { QMutexLocker lock(&mutex); impl->stop=false; }
    impl->worker=std::thread([this] {
        std::vector<char> decoded(8192*32);
        while(true) {
            QMutexLocker lock(&mutex);
            const int frameBytes=impl->format.bytesPerFrame();
            while(!impl->stop && impl->ring.size()-impl->count<size_t(frameBytes)) impl->changed.wait(&mutex);
            if(impl->stop) return;
            UInt32 frames=UInt32(std::min<size_t>(8192,(impl->ring.size()-impl->count)/frameBytes));
            AudioBufferList buffers{}; buffers.mNumberBuffers=1; buffers.mBuffers[0]={UInt32(impl->format.channelCount()),frames*UInt32(frameBytes),decoded.data()};
            lock.unlock(); const auto result=ExtAudioFileRead(impl->file,&frames,&buffers); lock.relock();
            if(impl->stop) return;
            if(result!=noErr || frames==0) {
                if(result!=noErr) impl->error=QString("Error de decodificación PCM (%1)").arg(result);
                impl->eof=true; impl->changed.wakeAll();
                QMetaObject::invokeMethod(this,[this]{ emit readyRead(); },Qt::QueuedConnection); return;
            }
            const size_t bytes=size_t(frames)*frameBytes, tail=(impl->head+impl->count)%impl->ring.size();
            const size_t first=std::min(bytes,impl->ring.size()-tail);
            std::memcpy(impl->ring.data()+tail,decoded.data(),first);
            if(bytes>first) std::memcpy(impl->ring.data(),decoded.data()+first,bytes-first);
            const bool wasEmpty=impl->count==0; impl->count+=bytes; impl->changed.wakeAll();
            if(wasEmpty) QMetaObject::invokeMethod(this,[this]{ emit readyRead(); },Qt::QueuedConnection);
        }
    });
#endif
}
qint64 NativeStream::readData(char* data,qint64 maximum) {
    QMutexLocker lock(&mutex);
    if(maximum<=0 || impl->ring.empty()) return 0;
    const size_t bytes=std::min<size_t>(size_t(maximum),impl->count);
    if(!bytes) { if(!impl->eof && !impl->stop) ++impl->starvations; return 0; }
    const size_t first=std::min(bytes,impl->ring.size()-impl->head);
    std::memcpy(data,impl->ring.data()+impl->head,first);
    if(bytes>first) std::memcpy(data+first,impl->ring.data(),bytes-first);
    impl->head=(impl->head+bytes)%impl->ring.size(); impl->count-=bytes; impl->changed.wakeAll();
    return qint64(bytes);
}
bool NativeStream::waitForReadyRead(int milliseconds) {
    QMutexLocker lock(&mutex);
    if(!impl->count && !impl->eof && !impl->stop) impl->changed.wait(&mutex,milliseconds<0?ULONG_MAX:static_cast<unsigned long>(milliseconds));
    return impl->count>0;
}
qint64 NativeStream::bufferedMilliseconds() const {
    QMutexLocker lock(&mutex);
    const auto bytesPerSecond=qint64(impl->format.sampleRate())*impl->format.bytesPerFrame();
    return bytesPerSecond?impl->count*1000/bytesPerSecond:0;
}
quint64 NativeStream::starvationCount() const { QMutexLocker lock(&mutex); return impl->starvations; }
#ifdef __APPLE__
static AudioDeviceID deviceID(const QByteArray& uid) {
    const auto text=CFStringCreateWithBytes(nullptr,reinterpret_cast<const UInt8*>(uid.constData()),uid.size(),kCFStringEncodingUTF8,false);
    AudioDeviceID device=0; UInt32 size=sizeof(device); AudioObjectPropertyAddress address{kAudioHardwarePropertyTranslateUIDToDevice,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    AudioObjectGetPropertyData(kAudioObjectSystemObject,&address,sizeof(text),&text,&size,&device); CFRelease(text); return device;
}
#endif
DeviceRateGuard::~DeviceRateGuard(){restore();}
QString DeviceRateGuard::request(const QByteArray& uid,int rate) {
    restore();
#ifdef __APPLE__
    const auto candidate=deviceID(uid); if(!candidate) return "Dispositivo no identificado; frecuencia sin cambios";
    AudioObjectPropertyAddress address{kAudioDevicePropertyNominalSampleRate,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    Float64 current=0; UInt32 size=sizeof(current);
    if(AudioObjectGetPropertyData(candidate,&address,0,nullptr,&size,&current)!=noErr) return "Frecuencia actual no disponible";
    if(current==rate) return "Frecuencia nominal ya coincide con el archivo";
    Boolean writable=false;
    if(AudioObjectIsPropertySettable(candidate,&address,&writable)!=noErr || !writable) return "El dispositivo no permite cambiar su frecuencia";
    device=candidate; previous=current; requested=rate; Float64 target=rate;
    if(AudioObjectSetPropertyData(candidate,&address,0,nullptr,sizeof(target),&target)!=noErr) { device=0; return "El dispositivo rechazó el cambio; frecuencia sin modificar"; }
    return QString("Cambio solicitado a %1 Hz; consulta la frecuencia reportada abajo").arg(rate);
#else
    Q_UNUSED(uid); Q_UNUSED(rate); return "Control de frecuencia nativo pendiente en Windows";
#endif
}
void DeviceRateGuard::restore() {
#ifdef __APPLE__
    if(device) {
        AudioObjectPropertyAddress address{kAudioDevicePropertyNominalSampleRate,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
        Float64 current=0; UInt32 size=sizeof(current);
        if(AudioObjectGetPropertyData(device,&address,0,nullptr,&size,&current)==noErr && current==requested) AudioObjectSetPropertyData(device,&address,0,nullptr,sizeof(previous),&previous);
    }
#endif
    device=0; previous=0; requested=0;
}
DeviceHogGuard::~DeviceHogGuard(){release();}
QString DeviceHogGuard::acquire(const QByteArray& uid) {
    release();
#ifdef __APPLE__
    const auto candidate=deviceID(uid); if(!candidate) return "Salida exclusiva no disponible: dispositivo no identificado";
    AudioObjectPropertyAddress address{kAudioDevicePropertyHogMode,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    if(!AudioObjectHasProperty(candidate,&address)) return "Esta salida no admite modo exclusivo";
    pid_t owner=-1; UInt32 size=sizeof(owner);
    if(AudioObjectGetPropertyData(candidate,&address,0,nullptr,&size,&owner)!=noErr) return "No se pudo leer el estado exclusivo";
    if(owner==getpid()) { device=candidate; return "Salida exclusiva ya activa"; }
    if(owner!=-1) return QString("Otra aplicación ya controla esta salida en exclusiva (PID %1)").arg(int(owner));
    Boolean settable=false;
    if(AudioObjectIsPropertySettable(candidate,&address,&settable)!=noErr || !settable) return "Esta salida no permite el modo exclusivo";
    const pid_t self=getpid();
    if(AudioObjectSetPropertyData(candidate,&address,0,nullptr,sizeof(self),&self)!=noErr) return "La salida rechazó el modo exclusivo";
    device=candidate; return "Salida exclusiva activada: el sistema no debería remezclar";
#else
    Q_UNUSED(uid); return "Salida exclusiva pendiente en Windows";
#endif
}
void DeviceHogGuard::release() {
#ifdef __APPLE__
    if(device) {
        AudioObjectPropertyAddress address{kAudioDevicePropertyHogMode,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
        pid_t owner=-1, free=-1; UInt32 size=sizeof(owner);
        if(AudioObjectGetPropertyData(device,&address,0,nullptr,&size,&owner)==noErr && owner==getpid()) AudioObjectSetPropertyData(device,&address,0,nullptr,sizeof(free),&free);
    }
#endif
    device=0;
}
