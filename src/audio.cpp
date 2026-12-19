#include "pch.h"
#include "audio.h"

namespace audio {

AudioSystem::~AudioSystem() {
    shutdown();
}

bool AudioSystem::init(bool headless, const std::filesystem::path& assetsDir) {
    if (headless) {
        m_enabled = false;
        return true;
    }

    if (FAILED(XAudio2Create(&m_xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR))) return false;
    if (FAILED(m_xaudio->CreateMasteringVoice(&m_master))) return false;

    m_enabled = true;
    loadWav(assetsDir / "audio" / "bgm_stage.wav", m_stageBgm);
    loadWav(assetsDir / "audio" / "bgm_boss.wav", m_bossBgm);
    loadWav(assetsDir / "audio" / "bgm_stage2.wav", m_stage2Bgm);
    loadWav(assetsDir / "audio" / "bgm_boss2.wav", m_boss2Bgm);
    buildProceduralSfx();

    // Create a small pool of mono 22050Hz 16-bit SFX voices
    WAVEFORMATEX sfxFmt{};
    sfxFmt.wFormatTag = WAVE_FORMAT_PCM;
    sfxFmt.nChannels = 1;
    sfxFmt.nSamplesPerSec = 22050;
    sfxFmt.wBitsPerSample = 16;
    sfxFmt.nBlockAlign = 2;
    sfxFmt.nAvgBytesPerSec = 44100;

    for (int i = 0; i < 16; ++i) {
        IXAudio2SourceVoice* v = nullptr;
        if (SUCCEEDED(m_xaudio->CreateSourceVoice(&v, &sfxFmt))) {
            m_sfxPool.push_back(v);
        }
    }
    return true;
}

void AudioSystem::shutdown() {
    stopBGM();
    for (auto* v : m_sfxPool) {
        if (v) {
            v->Stop(0);
            v->DestroyVoice();
        }
    }
    m_sfxPool.clear();
    if (m_master) {
        m_master->DestroyVoice();
        m_master = nullptr;
    }
    m_xaudio.Reset();
    m_enabled = false;
}

bool AudioSystem::loadWav(const std::filesystem::path& path, WavData& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;

    char riff[4];
    uint32_t fileSize = 0;
    char wave[4];
    f.read(riff, 4);
    f.read(reinterpret_cast<char*>(&fileSize), 4);
    f.read(wave, 4);
    if (std::memcmp(riff, "RIFF", 4) != 0 || std::memcmp(wave, "WAVE", 4) != 0) return false;

    bool gotFmt = false, gotData = false;
    while (f && (!gotFmt || !gotData)) {
        char chunkId[4];
        uint32_t chunkSize = 0;
        if (!f.read(chunkId, 4)) break;
        if (!f.read(reinterpret_cast<char*>(&chunkSize), 4)) break;

        if (std::memcmp(chunkId, "fmt ", 4) == 0) {
            std::vector<uint8_t> buf(chunkSize);
            f.read(reinterpret_cast<char*>(buf.data()), chunkSize);
            std::memcpy(&out.fmt, buf.data(), std::min<size_t>(chunkSize, sizeof(WAVEFORMATEX)));
            out.fmt.cbSize = 0;
            gotFmt = true;
        } else if (std::memcmp(chunkId, "data", 4) == 0) {
            out.pcm.resize(chunkSize);
            f.read(reinterpret_cast<char*>(out.pcm.data()), chunkSize);
            gotData = true;
        } else {
            f.seekg(chunkSize, std::ios::cur);
        }
    }
    return gotFmt && gotData;
}

void AudioSystem::buildProceduralSfx() {
    constexpr int SR = 22050;
    auto makeTone = [&](SfxId id, float durSec, auto sampleFn) {
        int n = static_cast<int>(SR * durSec);
        WavData& w = m_sfx[static_cast<size_t>(id)];
        w.fmt.wFormatTag = WAVE_FORMAT_PCM;
        w.fmt.nChannels = 1;
        w.fmt.nSamplesPerSec = SR;
        w.fmt.wBitsPerSample = 16;
        w.fmt.nBlockAlign = 2;
        w.fmt.nAvgBytesPerSec = SR * 2;
        w.pcm.resize(static_cast<size_t>(n) * 2);
        auto* dst = reinterpret_cast<int16_t*>(w.pcm.data());
        for (int i = 0; i < n; ++i) {
            float t = static_cast<float>(i) / SR;
            float u = static_cast<float>(i) / n;
            float s = std::clamp(sampleFn(t, u), -1.0f, 1.0f);
            dst[i] = static_cast<int16_t>(s * 24000.0f);
        }
    };

    uint32_t rng = 0x12345678u;
    auto noise = [&]() {
        rng = rng * 1664525u + 1013904223u;
        return (static_cast<float>(rng & 0xFFFF) / 32768.0f) - 1.0f;
    };

    // Shoot: crisp retro laser chirp
    makeTone(SfxId::Shoot, 0.07f, [&](float t, float u) {
        float freq = 1100.0f - 780.0f * u;
        float env = (1.0f - u) * 0.35f;
        return (std::sin(2.0f * std::numbers::pi_v<float> * freq * t) > 0 ? 1.0f : -1.0f) * env;
    });

    // Hit: short metallic tick
    makeTone(SfxId::Hit, 0.045f, [&](float t, float u) {
        float env = (1.0f - u) * 0.4f;
        return std::sin(2.0f * std::numbers::pi_v<float> * (520.0f - 180.0f * u) * t) * env;
    });

    // Explosion: retro lowpass-ish noise burst
    float lp = 0.0f;
    makeTone(SfxId::Explosion, 0.28f, [&](float t, float u) {
        lp = lp * 0.82f + noise() * 0.18f;
        float rumble = std::sin(2.0f * std::numbers::pi_v<float> * (95.0f - 50.0f * u) * t);
        return (lp * 2.2f + rumble * 0.4f) * (1.0f - u) * (1.0f - u) * 0.7f;
    });

    // Pickup: bright rising arpeggio
    makeTone(SfxId::Pickup, 0.14f, [&](float t, float u) {
        float f = (u < 0.5f) ? 660.0f : 990.0f;
        return std::sin(2.0f * std::numbers::pi_v<float> * f * t) * (1.0f - u) * 0.5f;
    });

    // Upgrade: triumphant 3-note chime
    makeTone(SfxId::Upgrade, 0.24f, [&](float t, float u) {
        float f = (u < 0.33f) ? 523.25f : (u < 0.66f ? 659.25f : 1046.5f);
        return (std::sin(2.0f * std::numbers::pi_v<float> * f * t) > 0 ? 0.6f : -0.6f) * (1.0f - u * 0.7f) * 0.5f;
    });

    // PlayerHit: heavy descending buzz
    makeTone(SfxId::PlayerHit, 0.30f, [&](float t, float u) {
        float f = 220.0f - 160.0f * u;
        return (std::sin(2.0f * std::numbers::pi_v<float> * f * t) + noise() * 0.4f) * (1.0f - u) * 0.65f;
    });

    // BossWarning: urgent alarm pulse
    makeTone(SfxId::BossWarning, 0.45f, [&](float t, float u) {
        float f = (std::fmod(t * 6.0f, 1.0f) < 0.5f) ? 880.0f : 620.0f;
        return std::sin(2.0f * std::numbers::pi_v<float> * f * t) * (1.0f - u * 0.3f) * 0.45f;
    });

    // BurstBlade: powerful sweeping energy wave
    makeTone(SfxId::BurstBlade, 0.40f, [&](float t, float u) {
        float f = 260.0f + 700.0f * std::sin(u * std::numbers::pi_v<float>);
        return (std::sin(2.0f * std::numbers::pi_v<float> * f * t) * 0.6f + noise() * 0.3f) * (1.0f - u) * 0.7f;
    });
}

void AudioSystem::startBgmLoop(const WavData& wav, float volume) {
    if (!m_enabled || !wav.valid()) return;
    stopBGM();
    if (FAILED(m_xaudio->CreateSourceVoice(&m_bgmVoice, &wav.fmt))) return;

    XAUDIO2_BUFFER buf{};
    buf.AudioBytes = static_cast<UINT32>(wav.pcm.size());
    buf.pAudioData = wav.pcm.data();
    buf.LoopCount = XAUDIO2_LOOP_INFINITE;
    m_bgmVoice->SetVolume(volume);
    m_bgmVoice->SubmitSourceBuffer(&buf);
    m_bgmVoice->Start(0);
}

void AudioSystem::playStageBGM(int stage) {
    int id = (stage == 2) ? 3 : 1;
    if (m_currentBgm == id) return;
    m_currentBgm = id;
    if (stage == 2 && m_stage2Bgm.valid()) {
        startBgmLoop(m_stage2Bgm, 0.42f);
    } else {
        startBgmLoop(m_stageBgm, 0.45f);
    }
}

void AudioSystem::playBossBGM(int stage) {
    int id = (stage == 2) ? 4 : 2;
    if (m_currentBgm == id) return;
    m_currentBgm = id;
    if (stage == 2 && m_boss2Bgm.valid()) {
        startBgmLoop(m_boss2Bgm, 0.46f);
    } else {
        startBgmLoop(m_bossBgm, 0.50f);
    }
}

void AudioSystem::stopBGM() {
    m_currentBgm = 0;
    if (m_bgmVoice) {
        m_bgmVoice->Stop(0);
        m_bgmVoice->DestroyVoice();
        m_bgmVoice = nullptr;
    }
}

void AudioSystem::playSfx(SfxId id, float volume) {
    if (!m_enabled || m_sfxPool.empty()) return;
    const WavData& w = m_sfx[static_cast<size_t>(id)];
    if (!w.valid()) return;

    IXAudio2SourceVoice* v = m_sfxPool[m_sfxCursor % m_sfxPool.size()];
    ++m_sfxCursor;
    v->Stop(0);
    v->FlushSourceBuffers();
    v->SetVolume(volume);

    XAUDIO2_BUFFER buf{};
    buf.AudioBytes = static_cast<UINT32>(w.pcm.size());
    buf.pAudioData = w.pcm.data();
    buf.Flags = XAUDIO2_END_OF_STREAM;
    v->SubmitSourceBuffer(&buf);
    v->Start(0);
}

} // namespace audio
