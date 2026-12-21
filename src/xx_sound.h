#pragma once
#include "xx_ptr.h"
#include "xx_queue.h"
#include <atomic>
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

		Sound();
		Sound(Sound const&) = delete;
		Sound& operator=(Sound const&) = delete;
		~Sound();

		// Call Init, Update and Shutdown on the same thread. A failed device
		// open is retried by Update unless headless or explicitly shut down.
		bool Init(bool headless = false);
		void Shutdown();
		// Returns 1 once when the device has been reopened.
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
		struct EndpointListener;
		Microsoft::WRL::ComPtr<EndpointListener> m_listener;

		struct EngineCallback final : IXAudio2EngineCallback {
			std::atomic<HRESULT> error{ S_OK };
			void STDMETHODCALLTYPE OnProcessingPassStart() override {}
			void STDMETHODCALLTYPE OnProcessingPassEnd() override {}
			void STDMETHODCALLTYPE OnCriticalError(HRESULT hr) override { error.store(hr); }
		} m_callback;

		struct ActiveVoice {
			SoundHandle h{};
			IXAudio2SourceVoice* voice{};
			bool isBgm{};
			Shared<SoundSource> source; // XAudio2 borrows the PCM until DestroyVoice.
		};

		bool OpenDevice();
		void CloseDevice();
		void RetryDevice(char const* operation, HRESULT hr);
		void ReclaimFinishedVoices();
		SoundHandle StartVoice(Shared<SoundSource> const& w, float volume, float pan, float speed, bool loop, bool isBgm);
		void ApplyPan(IXAudio2SourceVoice* voice, uint16_t srcChannels, float pan);

		bool m_enabled = false;
		uint64_t m_retryAt = 0;
		uint64_t m_nextNotificationRetry = 0;
		unsigned m_retryStep = 0;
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
