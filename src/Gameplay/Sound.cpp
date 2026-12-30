// Small mixer for .wav files on top of waveOut. One thread fills the buffers of the sound card.
#include "Gameplay/World.hpp"
#include <windows.h>
#include <mmsystem.h>
#include <array>
#include <atomic>
#include <filesystem>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <thread>

namespace {
constexpr int Rate = 44100, Frames = 882, Buffers = 4; // 20 ms each
struct FClip { std::vector<float> samples; int channels = 1; double rate = Rate; size_t Length() const { return samples.size() / size_t(channels); } };
struct FVoice { std::shared_ptr<const FClip> clip; double at = 0, step = 1; float left = 1, right = 1; bool loop = false; uint32_t handle = 0; };

uint32_t Read32(const char* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
uint16_t Read16(const char* p) { uint16_t v; std::memcpy(&v, p, 2); return v; }
/** PCM with 8, 16, 24 or 32 bits and 32 bit float, mono or stereo. */
std::shared_ptr<const FClip> LoadWave(const std::string& path) {
    std::ifstream file(std::filesystem::u8path(path), std::ios::binary);
    const std::string data((std::istreambuf_iterator<char>(file)), {});
    if (data.size() < 44 || data.compare(0, 4, "RIFF") || data.compare(8, 4, "WAVE")) return nullptr;
    int format = 0, channels = 0, rate = 0, bits = 0;
    for (size_t at = 12; at + 8 <= data.size();) {
        const size_t size = Read32(&data[at + 4]), body = at + 8;
        if (!data.compare(at, 4, "fmt ") && size >= 16 && body + size <= data.size()) {
            format = Read16(&data[body]); channels = Read16(&data[body + 2]); rate = int(Read32(&data[body + 4])); bits = Read16(&data[body + 14]);
            if (format == 0xFFFE && size >= 26) format = Read16(&data[body + 24]);
        } else if (!data.compare(at, 4, "data")) {
            const size_t bytes = std::min(size, data.size() - body), width = size_t(bits) / 8;
            if ((format != 1 && format != 3) || channels < 1 || channels > 2 || rate < 1000 || !width || width > 4 || (format == 3 && bits != 32)) return nullptr;
            auto clip = std::make_shared<FClip>();
            clip->channels = channels;
            clip->rate = rate;
            clip->samples.resize(bytes / width / size_t(channels) * size_t(channels));
            for (size_t i = 0; i < clip->samples.size(); ++i) {
                const auto* p = reinterpret_cast<const unsigned char*>(&data[body + i * width]);
                float value = 0;
                if (format == 3) std::memcpy(&value, p, 4);
                else if (width == 1) value = (float(p[0]) - 128) / 128;
                else { int32_t v = 0; for (size_t b = 0; b < width; ++b) v |= int32_t(uint32_t(p[b]) << (8 * (4 - width + b))); value = float(v / 2147483648.0); }
                clip->samples[i] = value;
            }
            return clip->samples.empty() ? nullptr : clip;
        }
        at = body + size + (size & 1);
    }
    return nullptr;
}

class FMixer {
public:
    ~FMixer() { Close(); }
    uint32_t Play(const std::string& file, float left, float right, float pitch, bool loop) {
        std::lock_guard<std::mutex> lock(guard);
        auto& clip = clips[file];
        if (!clip) clip = LoadWave("Engine/assets/sounds/" + file);
        if (!clip) { clips.erase(file); LOG_ERR("Sound " + file + " was not found in Engine/assets/sounds or is no .wav file"); return 0; }
        if (!Open()) return 0;
        if (voices.size() >= 32) voices.erase(voices.begin());
        FVoice voice;
        voice.clip = clip;
        voice.step = clip->rate / Rate * std::clamp(double(pitch), .05, 20.);
        voice.left = left;
        voice.right = right;
        voice.loop = loop;
        voice.handle = ++last;
        voices.push_back(voice);
        return voice.handle;
    }
    void Stop(uint32_t handle) { std::lock_guard<std::mutex> lock(guard); for (size_t i = voices.size(); i-- > 0;) if (!handle || voices[i].handle == handle) voices.erase(voices.begin() + std::ptrdiff_t(i)); if (!handle) clips.clear(); }
    std::atomic<float> volume{1};
private:
    std::mutex guard;
    std::map<std::string, std::shared_ptr<const FClip>> clips;
    std::vector<FVoice> voices;
    HWAVEOUT device = nullptr;
    HANDLE ready = nullptr;
    std::array<WAVEHDR, Buffers> headers{};
    std::array<std::array<int16_t, Frames * 2>, Buffers> memory{};
    std::thread worker;
    std::atomic<bool> stop{false};
    bool failed = false;
    uint32_t last = 0;

    bool Open() {
        if (device || failed) return device != nullptr;
        ready = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        WAVEFORMATEX format{WAVE_FORMAT_PCM, 2, Rate, Rate * 4, 4, 16, 0};
        if (waveOutOpen(&device, WAVE_MAPPER, &format, DWORD_PTR(ready), 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) { device = nullptr; failed = true; LOG_ERR("There is no sound device"); return false; }
        for (int i = 0; i < Buffers; ++i) { headers[size_t(i)] = {}; headers[size_t(i)].lpData = reinterpret_cast<LPSTR>(memory[size_t(i)].data()); headers[size_t(i)].dwBufferLength = Frames * 4; waveOutPrepareHeader(device, &headers[size_t(i)], sizeof(WAVEHDR)); headers[size_t(i)].dwFlags |= WHDR_DONE; }
        worker = std::thread([this] {
            while (!stop) {
                for (auto& header : headers) if (header.dwFlags & WHDR_DONE) { Mix(reinterpret_cast<int16_t*>(header.lpData)); header.dwFlags &= ~DWORD(WHDR_DONE); waveOutWrite(device, &header, sizeof header); }
                WaitForSingleObject(ready, 100);
            }
        });
        return true;
    }
    void Close() {
        stop = true;
        if (ready) SetEvent(ready);
        if (worker.joinable()) worker.join();
        if (device) { waveOutReset(device); for (auto& header : headers) waveOutUnprepareHeader(device, &header, sizeof header); waveOutClose(device); device = nullptr; }
        if (ready) CloseHandle(ready);
        ready = nullptr;
    }
    void Mix(int16_t* out) {
        std::array<float, Frames * 2> sum{};
        {
            std::lock_guard<std::mutex> lock(guard);
            for (auto& voice : voices) {
                const auto& clip = *voice.clip;
                const size_t length = clip.Length();
                for (int i = 0; i < Frames; ++i) {
                    if (voice.at >= double(length)) { if (!voice.loop) break; voice.at = std::fmod(voice.at, double(length)); }
                    const size_t a = size_t(voice.at), b = a + 1 < length ? a + 1 : voice.loop ? 0 : a;
                    const float t = float(voice.at - double(a));
                    const auto sample = [&](int channel) { const size_t c = size_t(std::min(channel, clip.channels - 1)), n = size_t(clip.channels); return clip.samples[a * n + c] * (1 - t) + clip.samples[b * n + c] * t; };
                    sum[size_t(i) * 2] += sample(0) * voice.left;
                    sum[size_t(i) * 2 + 1] += sample(1) * voice.right;
                    voice.at += voice.step;
                }
            }
            voices.erase(std::remove_if(voices.begin(), voices.end(), [](const auto& v) { return !v.loop && v.at >= double(v.clip->Length()); }), voices.end());
        }
        const float level = volume;
        // The curve keeps many loud sounds from crackling.
        for (size_t i = 0; i < sum.size(); ++i) out[i] = int16_t(std::tanh(sum[i] * level) * 32000);
    }
};
FMixer& Mixer() { static FMixer mixer; return mixer; }
bool s_Used = false;
}
uint32_t UGameplayStatics::PlaySound2D(const std::string& file, float volume, float pitch, bool loop) { s_Used = true; return Mixer().Play(file, volume, volume, pitch, loop); }
uint32_t UGameplayStatics::PlaySoundAtLocation(const std::string& file, const FVector& location, float volume, float pitch) {
    float left = volume, right = volume;
    if (const auto* world = GetWorld()) {
        const auto way = location - world->GetCameraLocation();
        const float level = volume / (1 + way.SizeSquared() * .02f), side = FVector::DotProduct(way.GetSafeNormal(), world->GetCameraRotation().RotateVector(FVector::RightVector));
        left = level * std::sqrt(.5f - side * .4f) * 1.41f;
        right = level * std::sqrt(.5f + side * .4f) * 1.41f;
    }
    s_Used = true;
    return Mixer().Play(file, left, right, pitch, false);
}
void UGameplayStatics::StopSound(uint32_t handle) { if (s_Used && handle) Mixer().Stop(handle); }
void UGameplayStatics::StopAllSounds() { if (s_Used) Mixer().Stop(0); }
void UGameplayStatics::SetMasterVolume(float volume) { Mixer().volume = std::clamp(volume, 0.f, 4.f); }
