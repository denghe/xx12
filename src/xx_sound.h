#pragma once
#include "xx_ptr.h"
#include "xx_queue.h"
#include <cstdint>
#include <filesystem>
#include <unordered_map>
#include <vector>
#include <wrl/client.h>
#include <xaudio2.h>

namespace xx {

	using SoundHandle = uint64_t;

	struct SoundSource {
		WAVEFORMATEX fmt{};
		std::vector<uint8_t> pcm;
		bool looping{};

		bool Valid() const { return !pcm.empty(); }
		bool LoadWav(std::filesystem::path const& path);
		bool LoadWavMemory(void const* buf, size_t len);
		// Returns 0 on success, nonzero on invalid input.
		int LoadRawWaveInterleaved(float const* samples, size_t totalFloats, int numChannels, uint32_t sampleRate = 48000);
		void SetLooping(bool b) { looping = b; }
	};

	struct Sound {
		// Maximum concurrent playbacks per sound source.
		int32_t playConcurrentCount{ 16 };
		std::unordered_map<Weak<SoundSource>, Queue<SoundHandle>> playingWavs;
		struct {
			SoundHandle h{};
			Weak<SoundSource> w;
			float volume{ 1.f };
			float pan{};
			float speed{ 1.f };
			bool loop{};
		} bgm;

		Sound() = default;
		Sound(Sound const&) = delete;
		Sound& operator=(Sound const&) = delete;
		~Sound();

		// Shut down on the thread that initialized the audio device.
		bool Init(bool headless = false);
		void Shutdown();
		int32_t Update();

		// Play with a limit on concurrent instances per SoundSource.
		SoundHandle Play(Shared<SoundSource> const& w, float volume = 1.f, float pan = 0.f, float speed = 1.f);
		SoundHandle PlayDirect(Shared<SoundSource> const& w, float volume = 1.f, float pan = 0.f, float speed = 1.f);
		void Stop(SoundHandle h);
		void StopAll(bool includeBGM = true);

		// Background music
		SoundHandle PlayBGM(Shared<SoundSource> const& w, float volume = 1.f, float pan = 0.f, float speed = 1.f, bool loop = true);
		void StopBGM();
		void SetBGMVolume(float v);

		void SetGlobalVolume(float v);
		void SetPauseAll(bool b);
		unsigned int GetActiveVoiceCount();
		bool IsEnabled() const { return m_enabled; }

	private:
		struct ActiveVoice {
			SoundHandle h{};
			IXAudio2SourceVoice* voice{};
			bool isBgm{};
		};

		void ReclaimFinishedVoices();
		SoundHandle StartVoice(Shared<SoundSource> const& w, float volume, float pan, float speed, bool loop, bool isBgm);
		void ApplyPan(IXAudio2SourceVoice* voice, uint16_t srcChannels, float pan);

		bool m_enabled = false;
		bool m_comInitialized = false;
		Microsoft::WRL::ComPtr<IXAudio2> m_xaudio;
		IXAudio2MasteringVoice* m_master = nullptr;
		XAUDIO2_VOICE_DETAILS m_masterDetails{};
		std::vector<ActiveVoice> m_voices;
		SoundHandle m_nextHandle = 1;
		float m_globalVolume = 1.f;
		bool m_paused = false;
	};

}
