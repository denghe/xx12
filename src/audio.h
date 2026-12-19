#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>
#include <wrl/client.h>
#include <xaudio2.h>

namespace audio {

enum class SfxId : int {
    Shoot = 0,
    Hit,
    Explosion,
    Pickup,
    Upgrade,
    PlayerHit,
    BossWarning,
    BurstBlade,
    Count
};

class AudioSystem {
public:
    AudioSystem() = default;
    ~AudioSystem();

    bool init(bool headless, const std::filesystem::path& assetsDir);
    void shutdown();

    void playStageBGM(int stage = 1);
    void playBossBGM(int stage = 1);
    void stopBGM();
    void playSfx(SfxId id, float volume = 0.55f);

private:
    struct WavData {
        WAVEFORMATEX fmt{};
        std::vector<uint8_t> pcm;
        bool valid() const { return !pcm.empty(); }
    };

    bool loadWav(const std::filesystem::path& path, WavData& out);
    void buildProceduralSfx();
    void startBgmLoop(const WavData& wav, float volume);

    bool m_enabled = false;
    Microsoft::WRL::ComPtr<IXAudio2> m_xaudio;
    IXAudio2MasteringVoice* m_master = nullptr;
    IXAudio2SourceVoice* m_bgmVoice = nullptr;

    WavData m_stageBgm;
    WavData m_bossBgm;
    WavData m_stage2Bgm;
    WavData m_boss2Bgm;
    int m_currentBgm = 0; // 0=none, 1=stage1, 2=boss1, 3=stage2, 4=boss2

    std::array<WavData, static_cast<size_t>(SfxId::Count)> m_sfx;
    std::vector<IXAudio2SourceVoice*> m_sfxPool;
    size_t m_sfxCursor = 0;
};

} // namespace audio
