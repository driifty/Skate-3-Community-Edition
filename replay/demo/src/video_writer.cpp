// ==== demo render ==== video_writer.hpp: Media Foundation's sink writer (H.264 / H.265 into .mp4), or a pipe into ffmpeg.
#include "skate3/replay/video_writer.hpp"

#include "skate3/io/long_path.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <execution>
#include <numeric>
#include <stdexcept>
#include <system_error>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <mftransform.h>
#include <codecapi.h>
#include <icodecapi.h>
#include <oleauto.h>
#include <wrl/client.h>

namespace skate3::replay::video {

struct Writer::Backend {
    virtual ~Backend() = default;
    virtual void frame(const std::uint8_t* rgba, std::size_t source_stride) = 0;
    virtual void sound(const std::int16_t*, std::size_t) {}
    virtual void close() = 0;
    virtual void abandon() = 0; // stop without finishing; the caller deletes the files
    std::string name;
    bool has_sound = false;
    std::string sound_note; // why a video asked to have sound has none
};

namespace {
using Microsoft::WRL::ComPtr;

std::string hex(HRESULT hr) {
    char text[16];
    std::snprintf(text, sizeof text, "0x%08lX", static_cast<unsigned long>(hr));
    return text;
}
void check(HRESULT hr, const char* what) {
    if (FAILED(hr)) throw std::runtime_error(std::string(what) + " failed (" + hex(hr) + ")");
}
std::string narrow(const std::wstring& wide) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(std::max(n, 0)), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), n, nullptr, nullptr);
    return out;
}
std::string shown(const std::filesystem::path& p) { return narrow(p.wstring()); }

// BT.709 primaries, transfer and matrix, limited range: on both the frames given and the stream written.
void colour(IMFMediaType* type) {
    type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
    type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
    type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
    type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
}

struct MediaFoundation final : Writer::Backend {
    ComPtr<IMFSinkWriter> writer;
    DWORD stream = 0, audio_stream = 0;
    std::uint32_t width = 0, height = 0, fps = 0;
    std::uint64_t index = 0, audio_index = 0;
    bool com = false, started = false;

    MediaFoundation(const Settings& s, std::uint32_t w, std::uint32_t h, const GUID& codec, bool allow_hardware) : width(w), height(h), fps(s.fps) {
        const HRESULT apartment = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        com = SUCCEEDED(apartment);
        if (FAILED(apartment) && apartment != RPC_E_CHANGED_MODE) check(apartment, "CoInitializeEx"); // the game's thread may already have its own apartment
        try {
            check(MFStartup(MF_VERSION), "Media Foundation (MFStartup)");
            started = true;
            const auto attempt = [&](bool with_sound) {
                if (s.megabits > 0.0) open(s, codec, allow_hardware, false, with_sound);
                else try { // by quality; an encoder that refuses its settings is asked again with a rate
                    open(s, codec, allow_hardware, true, with_sound);
                } catch (const std::exception&) {
                    writer.Reset();
                    { std::error_code gone; skate3::io::remove(s.file, gone); }
                    open(s, codec, allow_hardware, false, with_sound);
                }
            };
            if (!s.sound) attempt(false);
            else try {
                attempt(true);
            } catch (const std::exception& e) { // the picture alone, if that is what the encoder takes (a PC without the AAC encoder)
                writer.Reset();
                { std::error_code gone; skate3::io::remove(s.file, gone); }
                attempt(false);
                sound_note = std::string("Windows' AAC encoder refused the sound: ") + e.what();
            }
        } catch (...) {
            release();
            throw;
        }
    }
    ~MediaFoundation() override { release(); }

    void release() {
        writer.Reset();
        if (std::exchange(started, false)) MFShutdown();
        if (std::exchange(com, false)) CoUninitialize();
    }

    void open(const Settings& s, const GUID& codec, bool allow_hardware, bool by_quality, bool with_sound) {
        index = audio_index = 0;
        has_sound = false;
        ComPtr<IMFAttributes> attributes;
        check(MFCreateAttributes(&attributes, 2), "MFCreateAttributes");
        check(attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, allow_hardware ? TRUE : FALSE), "the hardware encoder switch");
        check(attributes->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4), "the container type");
        // The sink writer's own throttling stays on: it holds WriteSample while the encoder is behind, so the frames waiting
        // never pile up in memory however fast the game draws them. It is not a real-time limit.
        check(MFCreateSinkWriterFromURL(s.file.c_str(), nullptr, attributes.Get(), &writer), "opening the file (MFCreateSinkWriterFromURL)");
        const double megabits = s.megabits > 0.0 ? s.megabits : default_megabits(width, height, fps);
        const bool h264 = codec == MFVideoFormat_H264;

        ComPtr<IMFMediaType> out;
        check(MFCreateMediaType(&out), "MFCreateMediaType");
        out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        out->SetGUID(MF_MT_SUBTYPE, codec);
        out->SetUINT32(MF_MT_AVG_BITRATE, static_cast<UINT32>(std::min(megabits * 1e6, 4.0e9)));
        out->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        MFSetAttributeSize(out.Get(), MF_MT_FRAME_SIZE, width, height);
        MFSetAttributeRatio(out.Get(), MF_MT_FRAME_RATE, fps, 1);
        MFSetAttributeRatio(out.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        out->SetUINT32(MF_MT_MPEG2_PROFILE, h264 ? static_cast<UINT32>(eAVEncH264VProfile_High) : static_cast<UINT32>(eAVEncH265VProfile_Main_420_8));
        colour(out.Get());
        check(writer->AddStream(out.Get(), &stream), "the video stream (AddStream)");

        ComPtr<IMFMediaType> in;
        check(MFCreateMediaType(&in), "MFCreateMediaType");
        in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        in->SetUINT32(MF_MT_DEFAULT_STRIDE, width);
        in->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
        MFSetAttributeSize(in.Get(), MF_MT_FRAME_SIZE, width, height);
        MFSetAttributeRatio(in.Get(), MF_MT_FRAME_RATE, fps, 1);
        MFSetAttributeRatio(in.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        colour(in.Get());
        // Constant quality (ICodecAPI, handed to the encoder by the sink writer): every frame gets the bits its picture needs.
        const UINT32 quality = static_cast<UINT32>(std::clamp(s.quality > 0 ? s.quality : default_quality, 1, 100));
        ComPtr<IMFAttributes> parameters;
        if (by_quality) {
            check(MFCreateAttributes(&parameters, 2), "MFCreateAttributes");
            parameters->SetUINT32(CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_Quality);
            parameters->SetUINT32(CODECAPI_AVEncCommonQuality, quality);
        }
        check(writer->SetInputMediaType(stream, in.Get(), parameters.Get()), "no encoder takes this size and rate (SetInputMediaType)");
        if (with_sound) { // AAC, 48 kHz stereo at 192 kbit/s (the Microsoft AAC encoder's highest rate) from 16-bit PCM
            ComPtr<IMFMediaType> sound_out;
            check(MFCreateMediaType(&sound_out), "MFCreateMediaType");
            sound_out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            sound_out->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
            sound_out->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            sound_out->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, sound_rate);
            sound_out->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
            sound_out->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, 24000);
            check(writer->AddStream(sound_out.Get(), &audio_stream), "the sound stream (AddStream)");
            ComPtr<IMFMediaType> sound_in;
            check(MFCreateMediaType(&sound_in), "MFCreateMediaType");
            sound_in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
            sound_in->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
            sound_in->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
            sound_in->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, sound_rate);
            sound_in->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, 2);
            sound_in->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, 4);
            sound_in->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, sound_rate * 4);
            check(writer->SetInputMediaType(audio_stream, sound_in.Get(), nullptr), "the sound encoder (SetInputMediaType)");
        }
        check(writer->BeginWriting(), "starting the encoder (BeginWriting)");
        has_sound = with_sound;

        name = h264 ? "H.264" : "H.265";
        bool hardware = false;
        std::string friendly;
        bool quality_taken = false; // the encoder says it works by quality (one that ignored the request works at the rate)
        ComPtr<IMFTransform> transform;
        if (SUCCEEDED(writer->GetServiceForStream(stream, GUID_NULL, IID_PPV_ARGS(&transform))) && transform) {
            ComPtr<ICodecAPI> api;
            if (by_quality && SUCCEEDED(transform.As(&api)) && api) {
                VARIANT mode;
                VariantInit(&mode);
                if (SUCCEEDED(api->GetValue(&CODECAPI_AVEncCommonRateControlMode, &mode)))
                    quality_taken = (mode.vt == VT_UI4 || mode.vt == VT_I4) && mode.ulVal == static_cast<ULONG>(eAVEncCommonRateControlMode_Quality);
                VariantClear(&mode);
            }
            ComPtr<IMFAttributes> about;
            if (SUCCEEDED(transform->GetAttributes(&about)) && about) {
                UINT32 length = 0;
                hardware = SUCCEEDED(about->GetStringLength(MFT_ENUM_HARDWARE_URL_Attribute, &length));
                wchar_t text[160]{};
                if (SUCCEEDED(about->GetString(MFT_FRIENDLY_NAME_Attribute, text, 160, nullptr)) && text[0]) friendly = narrow(text);
            }
        }
        name += hardware ? ", the graphics card's encoder" : allow_hardware ? ", Windows' encoder" : ", Windows' software encoder";
        if (!friendly.empty()) name += " (" + friendly + ")";
        char rate[64];
        if (quality_taken) std::snprintf(rate, sizeof rate, ", quality %u", quality);
        else std::snprintf(rate, sizeof rate, ", %.0f Mbit/s", megabits);
        name += rate;
    }

    void frame(const std::uint8_t* rgba, std::size_t source_stride) override {
        if (!writer) throw std::runtime_error("the video file is closed");
        const DWORD size = width * height * 3 / 2;
        ComPtr<IMFMediaBuffer> buffer;
        check(MFCreateMemoryBuffer(size, &buffer), "MFCreateMemoryBuffer");
        BYTE* data = nullptr;
        check(buffer->Lock(&data, nullptr, nullptr), "locking a frame buffer");
        rgba_to_nv12(rgba, source_stride, width, height, data, width, data + std::size_t{width} * height, width);
        buffer->Unlock();
        check(buffer->SetCurrentLength(size), "a frame buffer's length");
        ComPtr<IMFSample> sample;
        check(MFCreateSample(&sample), "MFCreateSample");
        check(sample->AddBuffer(buffer.Get()), "a frame's sample");
        // 100 ns units, from the frame number: no drift however long the video is
        const LONGLONG at = static_cast<LONGLONG>(index * 10000000ull / fps), next = static_cast<LONGLONG>((index + 1) * 10000000ull / fps);
        check(sample->SetSampleTime(at), "a frame's time");
        check(sample->SetSampleDuration(next - at), "a frame's length");
        check(writer->WriteSample(stream, sample.Get()), "the encoder (WriteSample)");
        ++index;
    }

    void sound(const std::int16_t* lr, std::size_t frames) override {
        if (!writer) throw std::runtime_error("the video file is closed");
        if (!has_sound || !frames) return;
        const DWORD size = static_cast<DWORD>(frames * 4);
        ComPtr<IMFMediaBuffer> buffer;
        check(MFCreateMemoryBuffer(size, &buffer), "MFCreateMemoryBuffer");
        BYTE* data = nullptr;
        check(buffer->Lock(&data, nullptr, nullptr), "locking a sound buffer");
        std::memcpy(data, lr, size);
        buffer->Unlock();
        check(buffer->SetCurrentLength(size), "a sound buffer's length");
        ComPtr<IMFSample> sample;
        check(MFCreateSample(&sample), "MFCreateSample");
        check(sample->AddBuffer(buffer.Get()), "a sound sample");
        // 100 ns units, from the frame count (as the pictures' times): the two stay together however long the video is
        const LONGLONG at = static_cast<LONGLONG>(audio_index * 10000000ull / sound_rate), next = static_cast<LONGLONG>((audio_index + frames) * 10000000ull / sound_rate);
        check(sample->SetSampleTime(at), "a sound sample's time");
        check(sample->SetSampleDuration(next - at), "a sound sample's length");
        check(writer->WriteSample(audio_stream, sample.Get()), "the sound encoder (WriteSample)");
        audio_index += frames;
    }

    void close() override {
        if (!writer) return;
        const HRESULT hr = writer->Finalize();
        writer.Reset();
        check(hr, "finishing the file (Finalize)");
    }
    void abandon() override { writer.Reset(); } // (no Finalize: the sink writer lets go of the file)
};

std::filesystem::path find_ffmpeg() {
    std::error_code ec;
    std::wstring text(32768, L'\0');
    DWORD n = GetEnvironmentVariableW(L"SKATE3_FFMPEG", text.data(), static_cast<DWORD>(text.size()));
    if (n && n < text.size()) {
        const std::filesystem::path named(text.substr(0, n));
        if (skate3::io::is_regular_file(named, ec)) return named;
    }
    n = GetModuleFileNameW(nullptr, text.data(), static_cast<DWORD>(text.size()));
    if (n && n < text.size()) {
        const auto beside = std::filesystem::path(text.substr(0, n)).parent_path() / L"ffmpeg.exe";
        if (skate3::io::is_regular_file(beside, ec)) return beside;
    }
    n = SearchPathW(nullptr, L"ffmpeg.exe", nullptr, static_cast<DWORD>(text.size()), text.data(), nullptr);
    if (n && n < text.size()) return std::filesystem::path(text.substr(0, n));
    return {};
}

struct Ffmpeg final : Writer::Backend {
    HANDLE process = nullptr, pipe = nullptr;
    std::filesystem::path exe, log, target, video_part, sound_part;
    std::uint32_t width = 0, height = 0;
    bool faststart = false;
    // With sound: ffmpeg writes the picture to video_part while the sound goes into a WAV; close() joins the two into target.
    skate3::io::ofstream wav;
    std::uint64_t wav_frames = 0;

    static std::filesystem::path part(const std::filesystem::path& file, const wchar_t* what, const std::wstring& ext) {
        return file.parent_path() / (file.stem().wstring() + L".part-" + what + ext);
    }

    Ffmpeg(const Settings& s, std::uint32_t w, std::uint32_t h) : width(w), height(h) {
        exe = find_ffmpeg();
        if (exe.empty()) throw std::runtime_error("no ffmpeg.exe beside the game or on PATH");
        target = s.file;
        log = s.file;
        log += L".ffmpeg.log";
        std::wstring ext = s.file.extension().wstring();
        for (auto& c : ext) c = static_cast<wchar_t>(towlower(c));
        faststart = ext == L".mp4" || ext == L".mov" || ext == L".m4v";
        video_part = s.sound ? part(s.file, L"video", s.file.extension().wstring()) : s.file;
        std::wstring line = L"\"" + exe.wstring() + L"\" -hide_banner -loglevel error -y -f rawvideo -pixel_format rgba -video_size " +
                            std::to_wstring(w) + L"x" + std::to_wstring(h) + L" -framerate " + std::to_wstring(s.fps) +
                            L" -i pipe:0 -an -vf scale=out_color_matrix=bt709:out_range=tv,format=yuv420p,"
                            L"setparams=range=tv:color_primaries=bt709:color_trc=bt709:colorspace=bt709 -c:v libx264 -preset medium ";
        // libx264's constant rate factor from the 1..100 quality: 60 (the default) is 21, 75 is 16 (hard to tell from the
        // source), 100 is 8
        const int crf = static_cast<int>(std::lround(std::clamp(16.0 + (75 - (s.quality > 0 ? s.quality : default_quality)) * 0.32, 4.0, 45.0)));
        if (s.megabits > 0.0) line += L"-b:v " + std::to_wstring(static_cast<unsigned long long>(s.megabits * 1000.0)) + L"k ";
        else line += L"-crf " + std::to_wstring(crf) + L" ";
        line += L"-colorspace bt709 -color_primaries bt709 -color_trc bt709 -color_range tv ";
        if (faststart && !s.sound) line += L"-movflags +faststart ";
        line += L"\"" + video_part.wstring() + L"\"";

        SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE read = nullptr;
        if (!CreatePipe(&read, &pipe, &inherit, 1 << 20)) throw std::runtime_error("no pipe for ffmpeg");
        SetHandleInformation(pipe, HANDLE_FLAG_INHERIT, 0);
        DWORD error = 0;
        process = start(line, read, error);
        CloseHandle(read);
        if (!process) {
            CloseHandle(std::exchange(pipe, nullptr));
            throw std::runtime_error("ffmpeg (" + shown(exe) + ") did not start (error " + std::to_string(error) + ")");
        }
        name = "H.264 (libx264) through " + shown(exe) + (s.megabits > 0.0 ? std::string() : ", constant rate factor " + std::to_string(crf));
        if (s.sound) {
            sound_part = part(s.file, L"sound", L".wav");
            wav.open(sound_part, std::ios::binary | std::ios::trunc);
            if (wav) { wav_header(0); has_sound = true; }
            else sound_note = "the sound could not be written beside the video (" + shown(sound_part) + ")";
        }
    }
    ~Ffmpeg() override {
        if (pipe) CloseHandle(pipe);
        if (process) { // abandoned mid-way: do not leave it encoding
            if (WaitForSingleObject(process, 2000) == WAIT_TIMEOUT) TerminateProcess(process, 1);
            CloseHandle(process);
        }
        if (wav.is_open()) wav.close();
    }

    // ffmpeg with `line` (its own name first), its output into the log; stdin from `input` (or none). nullptr when it did not start.
    HANDLE start(std::wstring line, HANDLE input, DWORD& error) const {
        SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
        HANDLE said = CreateFileW(skate3::io::long_path(log).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        STARTUPINFOW si{};
        si.cb = sizeof si;
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = input;
        si.hStdOutput = said != INVALID_HANDLE_VALUE ? said : nullptr;
        si.hStdError = si.hStdOutput;
        PROCESS_INFORMATION pi{};
        const BOOL made = CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
        error = GetLastError();
        if (said != INVALID_HANDLE_VALUE) CloseHandle(said);
        if (!made) return nullptr;
        CloseHandle(pi.hThread);
        return pi.hProcess;
    }
    static DWORD finish(HANDLE p) {
        WaitForSingleObject(p, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(p, &code);
        CloseHandle(p);
        return code;
    }

    std::string said() const { // the last of what ffmpeg wrote
        std::string text;
        FILE* f = nullptr;
        if (_wfopen_s(&f, skate3::io::long_path(log).c_str(), L"rb") == 0 && f) {
            char block[2048];
            const std::size_t n = std::fread(block, 1, sizeof block, f);
            std::fclose(f);
            text.assign(block, n);
        }
        for (auto& c : text) if (c == '\r' || c == '\n') c = ' ';
        return text.empty() ? std::string("it said nothing") : text;
    }

    void write(const std::uint8_t* data, std::size_t size) {
        while (size) {
            DWORD done = 0;
            if (!WriteFile(pipe, data, static_cast<DWORD>(std::min<std::size_t>(size, 1u << 24)), &done, nullptr) || !done)
                throw std::runtime_error("ffmpeg stopped: " + said());
            data += done;
            size -= done;
        }
    }
    void frame(const std::uint8_t* rgba, std::size_t source_stride) override {
        if (!pipe) throw std::runtime_error("the video file is closed");
        const std::size_t row = std::size_t{width} * 4;
        if (source_stride == row) write(rgba, row * height);
        else for (std::uint32_t y = 0; y < height; ++y) write(rgba + source_stride * y, row);
    }
    void wav_header(std::uint64_t frames) {
        const auto put32 = [&](std::uint32_t v) { wav.write(reinterpret_cast<const char*>(&v), 4); };
        const auto put16 = [&](std::uint16_t v) { wav.write(reinterpret_cast<const char*>(&v), 2); };
        const auto bytes = static_cast<std::uint32_t>(std::min<std::uint64_t>(frames * 4, 0xFFFFFFF0u - 36));
        wav.write("RIFF", 4); put32(36 + bytes); wav.write("WAVEfmt ", 8); put32(16);
        put16(1); put16(2); put32(sound_rate); put32(sound_rate * 4); put16(4); put16(16);
        wav.write("data", 4); put32(bytes);
    }
    void sound(const std::int16_t* lr, std::size_t frames) override {
        if (!has_sound || !frames) return;
        wav.write(reinterpret_cast<const char*>(lr), static_cast<std::streamsize>(frames * 4));
        wav_frames += frames;
    }
    void close() override {
        if (!process) return;
        if (pipe) CloseHandle(std::exchange(pipe, nullptr)); // end of input: ffmpeg finishes the file
        const DWORD code = finish(std::exchange(process, nullptr));
        std::error_code ec;
        if (code != 0) {
            if (wav.is_open()) wav.close();
            if (!sound_part.empty()) { skate3::io::remove(sound_part, ec); skate3::io::remove(video_part, ec); }
            throw std::runtime_error("ffmpeg ended with code " + std::to_string(code) + ": " + said());
        }
        if (!sound_part.empty()) { // the picture and the sound into the file asked for; the picture alone when that fails
            if (wav.is_open()) { wav.seekp(0); wav_header(wav_frames); wav.close(); }
            bool joined = false;
            if (has_sound) {
                const std::wstring line = L"\"" + exe.wstring() + L"\" -hide_banner -loglevel error -y -i \"" + video_part.wstring() + L"\" -i \"" +
                                          sound_part.wstring() + L"\" -map 0:v:0 -map 1:a:0 -c:v copy -c:a aac -b:a 192k " +
                                          (faststart ? L"-movflags +faststart " : L"") + L"\"" + target.wstring() + L"\"";
                DWORD error = 0;
                if (const HANDLE p = start(line, nullptr, error)) joined = finish(p) == 0;
                if (!joined) sound_note = "ffmpeg could not add the sound: " + said();
            }
            if (joined) skate3::io::remove(video_part, ec);
            else {
                has_sound = false;
                skate3::io::remove(target, ec);
                skate3::io::rename(video_part, target, ec);
            }
            skate3::io::remove(sound_part, ec);
        }
        skate3::io::remove(log, ec);
    }
    void abandon() override {
        if (pipe) CloseHandle(std::exchange(pipe, nullptr));
        if (process) { TerminateProcess(process, 1); WaitForSingleObject(process, 5000); CloseHandle(std::exchange(process, nullptr)); }
        if (wav.is_open()) wav.close();
        std::error_code ec;
        if (!sound_part.empty()) { skate3::io::remove(sound_part, ec); skate3::io::remove(video_part, ec); }
        skate3::io::remove(log, ec);
    }
};

} // namespace

double default_megabits(std::uint32_t width, std::uint32_t height, std::uint32_t fps) {
    return std::clamp(static_cast<double>(width) * static_cast<double>(height) * static_cast<double>(fps) * 0.15 / 1e6, 2.0, 300.0);
}

void rgba_to_nv12(const std::uint8_t* rgba, std::size_t source_stride, std::uint32_t width, std::uint32_t height,
                  std::uint8_t* y_plane, std::size_t y_stride, std::uint8_t* uv_plane, std::size_t uv_stride) {
    // Y = 16 + 219 (0.2126 R + 0.7152 G + 0.0722 B) / 255; Cb, Cr = 128 + 224 (...) / 255: 16.16 fixed point, the chroma from
    // the 2 x 2 block's sum (two more bits).
    const auto luma = [](const std::uint8_t* p) {
        return static_cast<std::uint8_t>(((11966 * p[0] + 40254 * p[1] + 4064 * p[2] + 32768) >> 16) + 16);
    };
    std::vector<std::uint32_t> pairs(height / 2);
    std::iota(pairs.begin(), pairs.end(), 0u);
    std::for_each(std::execution::par, pairs.begin(), pairs.end(), [=](std::uint32_t pair) {
        const std::uint8_t* s0 = rgba + source_stride * (std::size_t{pair} * 2);
        const std::uint8_t* s1 = s0 + source_stride;
        std::uint8_t* y0 = y_plane + y_stride * (std::size_t{pair} * 2);
        std::uint8_t* y1 = y0 + y_stride;
        std::uint8_t* uv = uv_plane + uv_stride * pair;
        for (std::uint32_t x = 0; x + 1 < width; x += 2) {
            const std::uint8_t* a = s0 + std::size_t{x} * 4;
            const std::uint8_t* b = a + 4;
            const std::uint8_t* c = s1 + std::size_t{x} * 4;
            const std::uint8_t* d = c + 4;
            y0[x] = luma(a);
            y0[x + 1] = luma(b);
            y1[x] = luma(c);
            y1[x + 1] = luma(d);
            const int r = a[0] + b[0] + c[0] + d[0], g = a[1] + b[1] + c[1] + d[1], bl = a[2] + b[2] + c[2] + d[2];
            uv[x] = static_cast<std::uint8_t>((-6595 * r - 22189 * g + 28784 * bl + (128 << 18) + (1 << 17)) >> 18);
            uv[x + 1] = static_cast<std::uint8_t>((28784 * r - 26145 * g - 2639 * bl + (128 << 18) + (1 << 17)) >> 18);
        }
    });
}

Writer::Writer(const Settings& s) : file_(s.file) {
    if (s.fps < 1 || s.fps > 1000) throw std::runtime_error("a video needs 1 to 1000 frames a second");
    source_width_ = s.width;
    source_height_ = s.height;
    width_ = s.width & ~1u;
    height_ = s.height & ~1u;
    if (width_ < 16 || height_ < 16) throw std::runtime_error("the picture is too small for a video");
    if (s.encoder != "auto" && s.encoder != "h264" && s.encoder != "software" && s.encoder != "hevc" && s.encoder != "ffmpeg")
        throw std::runtime_error("the encoder is auto, h264, software, hevc or ffmpeg (not " + s.encoder + ")");
    std::error_code ec;
    if (s.file.has_parent_path()) skate3::io::create_directories(s.file.parent_path(), ec);
    std::wstring ext = s.file.extension().wstring();
    for (auto& c : ext) c = static_cast<wchar_t>(towlower(c));
    const bool mp4 = ext == L".mp4" || ext == L".m4v"; // what Windows' own writer makes; any other container is ffmpeg's
    const bool any = s.encoder == "auto";
    std::string said;
    const auto attempt = [&](const char* label, const auto& make) {
        if (backend_) return;
        try {
            backend_ = make();
        } catch (const std::exception& e) {
            said += std::string("\n  ") + label + ": " + e.what();
            skate3::io::remove(s.file, ec); // what a refused attempt left
        }
    };
    if ((any && mp4) || s.encoder == "h264")
        attempt("H.264, graphics card", [&] { return std::make_unique<MediaFoundation>(s, width_, height_, MFVideoFormat_H264, true); });
    if ((any && mp4) || s.encoder == "h264" || s.encoder == "software")
        attempt("H.264, software", [&] { return std::make_unique<MediaFoundation>(s, width_, height_, MFVideoFormat_H264, false); });
    if ((any && mp4) || s.encoder == "hevc")
        attempt("H.265", [&] { return std::make_unique<MediaFoundation>(s, width_, height_, MFVideoFormat_HEVC, true); });
    if (any || s.encoder == "ffmpeg") attempt("ffmpeg", [&] { return std::make_unique<Ffmpeg>(s, width_, height_); });
    if (!backend_)
        throw std::runtime_error("no video encoder could write " + shown(s.file) + " at " + std::to_string(width_) + "x" + std::to_string(height_) + ", " +
                                 std::to_string(s.fps) + " frames a second:" + said +
                                 "\n  (H.264 stops near 2560x1440 at 144 or 1920x1080 at 240; above that it takes a graphics card with an H.265 encoder, or\n"
                                 "   ffmpeg.exe beside the game. A smaller size or a lower rate always works.)");
    name_ = backend_->name;
    sound_note_ = backend_->sound_note;
    if (backend_->has_sound) name_ += ", sound AAC 192 kbit/s";
}

Writer::~Writer() = default;

bool Writer::has_sound() const { return backend_ && backend_->has_sound; }

void Writer::sound(const std::int16_t* lr, std::size_t frames) {
    if (!backend_) throw std::runtime_error("the video file is closed");
    if (!backend_->has_sound) return;
    backend_->sound(lr, frames);
    sound_frames_ += frames;
}

void Writer::frame(const std::uint8_t* rgba, std::uint32_t width, std::uint32_t height) {
    if (!backend_) throw std::runtime_error("the video file is closed");
    if (width != source_width_ || height != source_height_)
        throw std::runtime_error("the picture changed size during the video (" + std::to_string(width) + "x" + std::to_string(height) + ")");
    backend_->frame(rgba, std::size_t{width} * 4);
    ++frames_;
}

void Writer::abandon() {
    if (!backend_) return;
    const auto backend = std::move(backend_);
    try { backend->abandon(); } catch (...) {}
    std::error_code ec;
    skate3::io::remove(file_, ec);
}

void Writer::close() {
    if (!backend_) return;
    const auto backend = std::move(backend_);
    backend->close();
    if (!backend->sound_note.empty()) sound_note_ = backend->sound_note; // (ffmpeg joins the sound in when the file is finished)
}

} // namespace skate3::replay::video
