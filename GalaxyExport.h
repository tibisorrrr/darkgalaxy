#pragma once
#include "GalaxyAudio.h"
#include <juce_audio_utils/juce_audio_utils.h>
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#endif

namespace galaxy {
inline bool writeWave(const Audio& audio,const juce::File& file) {
    juce::FileOutputStream out(file);
    if(!out.openedOk() || !out.setPosition(0) || out.truncate().failed()) return false;
    auto frames=audio.left.size();
    if(frames!=audio.right.size() || frames>0x0fffffffu) return false;
    auto bytes=static_cast<int>(frames*6);
    out.write("RIFF",4); out.writeInt(36+bytes); out.write("WAVEfmt ",8); out.writeInt(16);
    out.writeShort(1); out.writeShort(2); out.writeInt(sampleRate); out.writeInt(sampleRate*6);
    out.writeShort(6); out.writeShort(24); out.write("data",4); out.writeInt(bytes);
    std::array<unsigned char,6*1024> block{};
    for(size_t start=0;start<frames;start+=1024) {
        size_t n=std::min<size_t>(1024,frames-start);
        for(size_t i=0;i<n;++i) for(int ch=0;ch<2;++ch) {
            float v=ch==0?audio.left[start+i]:audio.right[start+i];
            int sample=static_cast<int>(std::clamp(v,-1.0f,1.0f)*8388607.0f);
            for(int j=0;j<3;++j) block[i*6+ch*3+j]=static_cast<unsigned char>((static_cast<unsigned>(sample)>>(8*j))&255);
        }
        if(!out.write(block.data(),n*6)) return false;
    }
    out.flush(); return out.getStatus().wasOk();
}
#if JUCE_WINDOWS
inline bool writeMp3(const Audio& audio,const juce::File& file,const std::atomic<bool>* cancel=nullptr) {
    using Microsoft::WRL::ComPtr;
    struct Session {
        HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        bool mf=false;
        Session() {if(SUCCEEDED(com)) mf=SUCCEEDED(MFStartup(MF_VERSION));}
        ~Session() {if(mf) MFShutdown(); if(SUCCEEDED(com)) CoUninitialize();}
    } session;
    if(!session.mf || audio.left.empty() || audio.left.size()!=audio.right.size()) return false;
    ComPtr<IMFCollection> types;
    DWORD flags=(MFT_ENUM_FLAG_ALL & ~MFT_ENUM_FLAG_FIELDOFUSE)|MFT_ENUM_FLAG_SORTANDFILTER;
    if(FAILED(MFTranscodeGetAudioOutputAvailableTypes(MFAudioFormat_MP3,flags,nullptr,types.GetAddressOf()))) return false;
    DWORD count=0; if(FAILED(types->GetElementCount(&count))) return false;
    ComPtr<IMFMediaType> output; int best=-1;
    for(DWORD i=0;i<count;++i) {
        ComPtr<IUnknown> obj; ComPtr<IMFMediaType> type;
        if(FAILED(types->GetElement(i,obj.GetAddressOf())) || FAILED(obj.As(&type))) continue;
        UINT32 rate=0,channels=0,avg=0;
        type->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&rate);
        type->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&channels);
        type->GetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,&avg);
        if(rate!=sampleRate || channels!=2) continue;
        if(static_cast<int>(avg)>best && avg<=40000) {best=static_cast<int>(avg); output=type;}
    }
    if(!output) return false;
    ComPtr<IMFAttributes> attrs;
    if(FAILED(MFCreateAttributes(attrs.GetAddressOf(),2)) ||
       FAILED(attrs->SetGUID(MF_TRANSCODE_CONTAINERTYPE,MFTranscodeContainerType_MP3)) ||
       FAILED(attrs->SetUINT32(MF_SINK_WRITER_DISABLE_THROTTLING,TRUE))) return false;
    ComPtr<IMFSinkWriter> writer;
    if(FAILED(MFCreateSinkWriterFromURL(file.getFullPathName().toWideCharPointer(),nullptr,attrs.Get(),writer.GetAddressOf()))) return false;
    DWORD stream=0;
    if(FAILED(writer->AddStream(output.Get(),&stream))) return false;
    ComPtr<IMFMediaType> input;
    if(FAILED(MFCreateMediaType(input.GetAddressOf())) ||
       FAILED(input->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio)) ||
       FAILED(input->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM)) ||
       FAILED(input->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS,2)) ||
       FAILED(input->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,sampleRate)) ||
       FAILED(input->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,16)) ||
       FAILED(input->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT,4)) ||
       FAILED(input->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND,sampleRate*4)) ||
       FAILED(input->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT,TRUE)) ||
       FAILED(writer->SetInputMediaType(stream,input.Get(),nullptr)) ||
       FAILED(writer->BeginWriting())) return false;
    constexpr size_t chunk=2048;
    for(size_t start=0;start<audio.left.size();start+=chunk) {
        if(cancel && cancel->load()) return false;
        DWORD n=static_cast<DWORD>(std::min(chunk,audio.left.size()-start)), bytes=n*4;
        ComPtr<IMFMediaBuffer> buffer;
        if(FAILED(MFCreateMemoryBuffer(bytes,buffer.GetAddressOf()))) return false;
        BYTE* data=nullptr;
        if(FAILED(buffer->Lock(&data,nullptr,nullptr))) return false;
        auto* pcm=reinterpret_cast<std::int16_t*>(data);
        for(DWORD i=0;i<n;++i) {
            pcm[2*i]=static_cast<std::int16_t>(std::clamp(audio.left[start+i],-1.0f,1.0f)*32767);
            pcm[2*i+1]=static_cast<std::int16_t>(std::clamp(audio.right[start+i],-1.0f,1.0f)*32767);
        }
        if(FAILED(buffer->Unlock()) || FAILED(buffer->SetCurrentLength(bytes))) return false;
        ComPtr<IMFSample> sample;
        LONGLONG time=static_cast<LONGLONG>(start)*10000000/sampleRate;
        LONGLONG end=static_cast<LONGLONG>(start+n)*10000000/sampleRate;
        if(FAILED(MFCreateSample(sample.GetAddressOf())) || FAILED(sample->AddBuffer(buffer.Get())) ||
           FAILED(sample->SetSampleTime(time)) || FAILED(sample->SetSampleDuration(end-time)) ||
           FAILED(writer->WriteSample(stream,sample.Get()))) return false;
    }
    return SUCCEEDED(writer->Finalize());
}
#else
inline bool writeMp3(const Audio&,const juce::File&,const std::atomic<bool>* =nullptr) {return false;}
#endif
}

