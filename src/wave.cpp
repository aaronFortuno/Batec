#include "wave.hpp"
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
using Microsoft::WRL::ComPtr;

static bool decode(const std::wstring& path, Peaks& out,
                   const std::atomic<unsigned>& version, unsigned id) {
    ComPtr<IMFSourceReader> reader;
    ComPtr<IMFMediaType> type;
    const DWORD stream = DWORD(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
    if(FAILED(MFCreateSourceReaderFromURL(path.c_str(),nullptr,&reader)) ||
       FAILED(reader->SetStreamSelection(DWORD(MF_SOURCE_READER_ALL_STREAMS),FALSE)) ||
       FAILED(reader->SetStreamSelection(stream,TRUE)) ||
       FAILED(MFCreateMediaType(&type)) ||
       FAILED(type->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio)) ||
       FAILED(type->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM)) ||
       FAILED(type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16)) ||
       FAILED(reader->SetCurrentMediaType(stream,nullptr,type.Get()))) return false;
    ComPtr<IMFMediaType> actual;
    if(FAILED(reader->GetCurrentMediaType(stream,&actual))) return false;
    UINT32 rate=MFGetAttributeUINT32(actual.Get(),MF_MT_AUDIO_SAMPLES_PER_SECOND,0);
    UINT32 channels=MFGetAttributeUINT32(actual.Get(),MF_MT_AUDIO_NUM_CHANNELS,0);
    if(!rate||!channels||MFGetAttributeUINT32(actual.Get(),MF_MT_AUDIO_BITS_PER_SAMPLE,0)!=16) return false;
    PROPVARIANT value{};
    if(FAILED(reader->GetPresentationAttribute(DWORD(MF_SOURCE_READER_MEDIASOURCE),MF_PD_DURATION,&value))) return false;
    double duration=value.vt==VT_UI8?double(value.uhVal.QuadPart):0;
    PropVariantClear(&value);
    if(duration<=0 || duration>900e7) return false;
    const double bins=out.size()/duration;
    const double perSample=1e7*bins/(double(rate)*channels);
    for(unsigned rounds=0;rounds<200000 && version==id;rounds++){
        DWORD flags=0; LONGLONG timestamp=0;
        ComPtr<IMFSample> sample;
        if(FAILED(reader->ReadSample(stream,0,nullptr,&flags,&timestamp,&sample))) return false;
        if(flags&MF_SOURCE_READERF_ENDOFSTREAM) return true;
        if(!sample) continue;
        ComPtr<IMFMediaBuffer> buffer;
        BYTE* bytes=nullptr; DWORD size=0;
        if(FAILED(sample->ConvertToContiguousBuffer(&buffer)) ||
           FAILED(buffer->Lock(&bytes,nullptr,&size))) return false;
        auto pcm=reinterpret_cast<short*>(bytes);
        double start=double(timestamp)*bins;
        for(DWORD i=0;i<size/2;i+=4){
            double k=start+i*perSample;
            if(k>=0 && k<out.size()){
                auto& peak=out[size_t(k)];
                peak=std::max(peak,float(std::abs(int(pcm[i]))));
            }
        }
        buffer->Unlock();
    }
    return false;
}
void Wave::run(){
    SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_BELOW_NORMAL);
    if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return;
    if (SUCCEEDED(MFStartup(MF_VERSION,MFSTARTUP_LITE))){
        for(;;){
            std::unique_lock lock(guard);
            changed.wait(lock,[&]{return done||!pending.empty();});
            if(done) break;
            auto file=std::move(pending); pending.clear();
            unsigned id=generation;
            lock.unlock();
            Peaks result{};
            if(!decode(file,result,generation,id)) continue;
            float peak=std::max(1.f,*std::max_element(result.begin(),result.end()));
            for(auto& v:result) v=std::sqrt(v/peak);
            lock.lock();
            if(generation==id){
                published=result; finished=id;
                PostMessageW(owner,WAVE_READY,0,0);
            }
        }
        MFShutdown();
    }
    CoUninitialize();
}
void Wave::request(HWND window,const std::wstring& file){
    std::lock_guard lock(guard);
    ++generation; pending=file; owner=window;
    if(file.empty()) return;
    if(!worker.joinable()){
        // Some editions of Windows ship without Media Foundation.
        if(!LoadLibraryExW(L"mfplat.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32) ||
           !LoadLibraryExW(L"mfreadwrite.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)) return;
        worker=std::thread(&Wave::run,this);
    }
    changed.notify_one();
}
bool Wave::take(Peaks& dest){
    std::lock_guard lock(guard);
    if(!finished || finished!=generation) return false;
    dest=published;
    return true;
}
void Wave::stop(){
    { std::lock_guard lock(guard); done=true; ++generation; }
    changed.notify_one();
    if(worker.joinable())worker.join();
}
