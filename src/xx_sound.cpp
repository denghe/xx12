#include "xx_sound.h"
#include "xx_log.h"
#include <algorithm>
#include <cassert>
#include <cstring>
#include <format>
#include <fstream>
#include <mmdeviceapi.h>
#include <wrl/implements.h>

namespace xx {
namespace {

	bool ParseWavStream(std::istream& f, WAVEFORMATEX& outFmt, std::vector<uint8_t>& outPcm) {
		char riff[4];
		uint32_t fileSize = 0;
		char wave[4];
		if (!f.read(riff, 4)) return false;
		if (!f.read(reinterpret_cast<char*>(&fileSize), 4)) return false;
		if (!f.read(wave, 4)) return false;
		if (std::memcmp(riff, "RIFF", 4) != 0 || std::memcmp(wave, "WAVE", 4) != 0) return false;

		outFmt = {};
		outPcm.clear();
		bool gotFmt = false, gotData = false;
		while (f && (!gotFmt || !gotData)) {
			char chunkId[4];
			uint32_t chunkSize = 0;
			if (!f.read(chunkId, 4)) break;
			if (!f.read(reinterpret_cast<char*>(&chunkSize), 4)) break;

			if (std::memcmp(chunkId, "fmt ", 4) == 0) {
				std::vector<uint8_t> buf(chunkSize);
				if (!f.read(reinterpret_cast<char*>(buf.data()), chunkSize)) return false;
				std::memcpy(&outFmt, buf.data(), std::min<size_t>(chunkSize, sizeof(WAVEFORMATEX)));
				outFmt.cbSize = 0;
				gotFmt = true;
			} else if (std::memcmp(chunkId, "data", 4) == 0) {
				outPcm.resize(chunkSize);
				if (!f.read(reinterpret_cast<char*>(outPcm.data()), chunkSize)) return false;
				gotData = true;
			} else {
				f.seekg(chunkSize, std::ios::cur);
			}
		}
		return gotFmt && gotData && !outPcm.empty();
	}

	struct MemBuf : std::streambuf {
		MemBuf(char const* data, size_t size) {
			auto* p = const_cast<char*>(data);
			setg(p, p, p + size);
		}
		pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode) override {
			char* target = nullptr;
			if (dir == std::ios_base::cur) target = gptr() + off;
			else if (dir == std::ios_base::beg) target = eback() + off;
			else if (dir == std::ios_base::end) target = egptr() + off;
			if (!target || target < eback() || target > egptr()) return pos_type(off_type(-1));
			setg(eback(), target, egptr());
			return pos_type(target - eback());
		}
	};

} // namespace

	bool SoundSource::LoadWav(std::filesystem::path const& path) {
		std::ifstream f(path, std::ios::binary);
		if (!f) return false;
		return ParseWavStream(f, fmt, pcm);
	}

	bool SoundSource::LoadWavMemory(void const* buf, size_t len) {
		if (!buf || len < 12) return false;
		MemBuf mb(static_cast<char const*>(buf), len);
		std::istream is(&mb);
		return ParseWavStream(is, fmt, pcm);
	}

	int SoundSource::LoadRawWaveInterleaved(float const* samples, size_t totalFloats, int numChannels, uint32_t sampleRate) {
		if (!samples || totalFloats == 0 || numChannels <= 0 || sampleRate == 0) return -1;
		fmt = {};
		fmt.wFormatTag = WAVE_FORMAT_PCM;
		fmt.nChannels = static_cast<WORD>(numChannels);
		fmt.nSamplesPerSec = sampleRate;
		fmt.wBitsPerSample = 16;
		fmt.nBlockAlign = static_cast<WORD>(numChannels * 2);
		fmt.nAvgBytesPerSec = sampleRate * fmt.nBlockAlign;

		pcm.resize(totalFloats * sizeof(int16_t));
		auto* dst = reinterpret_cast<int16_t*>(pcm.data());
		for (size_t i = 0; i < totalFloats; ++i) {
			float s = std::clamp(samples[i], -1.0f, 1.0f);
			dst[i] = static_cast<int16_t>(s * 32767.0f);
		}
		return 0;
	}

	// MMDevice callbacks can outlive an individual XAudio2 engine. Never
	// touch Sound or open devices on the notification thread.
	struct Sound::EndpointListener final : Microsoft::WRL::RuntimeClass<
		Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IMMNotificationClient> {
		Microsoft::WRL::ComPtr<IMMDeviceEnumerator> enumerator;
		std::atomic<bool> changed{};

		bool Register() {
			return SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
				IID_PPV_ARGS(&enumerator))) && SUCCEEDED(enumerator->RegisterEndpointNotificationCallback(this));
		}
		void Unregister() {
			enumerator->UnregisterEndpointNotificationCallback(this);
			enumerator.Reset();
		}
		HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow flow, ERole role, LPCWSTR id) override {
			if (flow == eRender && role != eCommunications && id) changed.store(true);
			return S_OK;
		}
		HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD state) override {
			if (state == DEVICE_STATE_ACTIVE) changed.store(true);
			return S_OK;
		}
		HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override {
			changed.store(true);
			return S_OK;
		}
		HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; }
		HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, PROPERTYKEY const) override { return S_OK; }
	};

	Sound::Sound() = default;

	Sound::~Sound() {
		Shutdown();
	}

	bool Sound::Init(bool headless) {
		Shutdown();
		m_paused = false;
		return headless || OpenDevice();
	}

	void Sound::RetryDevice(char const* operation, HRESULT hr) {
		CloseDevice();
		if (!m_retryAt) {
			XX_LOG_ERROR(std::format("Audio: {} failed (0x{:08X}), retrying default output", operation, uint32_t(hr)));
		}
		static constexpr unsigned delaysMs[]{ 1000, 5000, 15000, 60000 };
		m_retryAt = GetTickCount64() + delaysMs[m_retryStep];
		if (m_retryStep + 1 < std::size(delaysMs)) ++m_retryStep;
	}

	bool Sound::OpenDevice() {
		auto fail = [this](char const* operation, HRESULT hr) {
			RetryDevice(operation, hr);
			return false;
		};
		// CreateMasteringVoice requires COM. S_FALSE also needs a matching
		// CoUninitialize. RPC_E_CHANGED_MODE leaves the caller's apartment intact.
		if (!m_comInitialized) {
			auto hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
			m_comInitialized = SUCCEEDED(hr);
			if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return fail("CoInitializeEx", hr);
		}
		// Keep listening even when no playback device exists. Registration is
		// optional: timed retries still work if the audio service is down.
		if (!m_listener) {
			auto listener = Microsoft::WRL::Make<EndpointListener>();
			if (listener && listener->Register()) m_listener = std::move(listener);
		}

		auto hr = XAudio2Create(&m_xaudio, 0, XAUDIO2_DEFAULT_PROCESSOR);
		if (FAILED(hr)) return fail("XAudio2Create", hr);
		hr = m_xaudio->RegisterForCallbacks(&m_callback);
		if (FAILED(hr)) {
			m_xaudio.Reset();
			return fail("RegisterForCallbacks", hr);
		}
		hr = m_xaudio->CreateMasteringVoice(&m_master);
		if (FAILED(hr)) return fail("CreateMasteringVoice", hr);
		m_master->GetVoiceDetails(&m_masterDetails);
		m_master->SetVolume(m_globalVolume);
		m_retryAt = 0;
		m_nextNotificationRetry = 0;
		m_retryStep = 0;
		m_enabled = true;
		return true;
	}

	void Sound::Shutdown() {
		m_retryAt = 0;
		m_nextNotificationRetry = 0;
		m_retryStep = 0;
		bgm = {};
		CloseDevice();
		if (m_listener) {
			m_listener->Unregister();
			m_listener.Reset();
		}
		if (m_comInitialized) {
			m_comInitialized = false;
			CoUninitialize();
		}
	}

	void Sound::CloseDevice() {
		if (m_xaudio) m_xaudio->UnregisterForCallbacks(&m_callback);
		for (auto& av : m_voices) {
			if (av.voice) {
				av.voice->Stop(0);
				av.voice->DestroyVoice();
			}
		}
		m_voices.clear();
		playingWavs.clear();
		bgm.h = 0;
		if (m_master) {
			m_master->DestroyVoice();
			m_master = nullptr;
		}
		m_xaudio.Reset();
		m_callback.error.store(S_OK);
		m_enabled = false;
	}

	void Sound::ReclaimFinishedVoices() {
		size_t write = 0;
		for (size_t i = 0; i < m_voices.size(); ++i) {
			auto& av = m_voices[i];
			XAUDIO2_VOICE_STATE state{};
			av.voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
			if (state.BuffersQueued == 0) {
				if (av.isBgm) bgm = {};
				av.voice->Stop(0);
				av.voice->DestroyVoice();
			} else {
				if (write != i) m_voices[write] = std::move(av);
				++write;
			}
		}
		m_voices.resize(write);
	}

	int32_t Sound::Update() {
		// XAudio2 callbacks run on the audio thread. Only the owning thread
		// may tear down the voices, balance COM and reopen the endpoint.
		if (auto hr = m_callback.error.load(); FAILED(hr)) {
			RetryDevice("OnCriticalError", hr);
		}
		if (m_retryAt) {
			auto now = GetTickCount64();
			// A single reconnect can generate several events. Allow the first
			// immediately, then coalesce further notifications for one second.
			if (now < m_retryAt && (now < m_nextNotificationRetry || !m_listener || !m_listener->changed.load())) return 0;
			if (m_listener && m_listener->changed.exchange(false)) m_nextNotificationRetry = now + 1000;
			if (!OpenDevice()) return 0;
			if (auto source = bgm.w.Lock()) {
				bgm.h = StartVoice(source, bgm.volume, bgm.pan, bgm.speed, bgm.loop, true);
			}
			return 1;
		}
		if (!m_enabled) return 0;
		// XAudio2's virtual client handles routing while the engine is healthy.
		if (m_listener && m_listener->changed.load()) m_listener->changed.store(false);
		ReclaimFinishedVoices();
		std::erase_if(playingWavs, [](auto const& kv) { return !kv.first; });
		return 0;
	}

	void Sound::ApplyPan(IXAudio2SourceVoice* voice, uint16_t srcChannels, float pan) {
		if (!voice || !m_master || m_masterDetails.InputChannels < 2 || srcChannels == 0) return;
		pan = std::clamp(pan, -1.0f, 1.0f);
		float left = std::min(1.0f, 1.0f - pan);
		float right = std::min(1.0f, 1.0f + pan);
		UINT32 dstChannels = m_masterDetails.InputChannels;
		std::vector<float> matrix(static_cast<size_t>(srcChannels) * dstChannels, 0.0f);
		if (srcChannels == 1) {
			matrix[0] = left;
			matrix[1] = right;
		} else {
			for (UINT32 ch = 0; ch < std::min<UINT32>(srcChannels, dstChannels); ++ch) {
				float gain = (ch == 0) ? left : ((ch == 1) ? right : 1.0f);
				matrix[static_cast<size_t>(ch) * srcChannels + ch] = gain;
			}
		}
		voice->SetOutputMatrix(m_master, srcChannels, dstChannels, matrix.data());
	}

	SoundHandle Sound::StartVoice(Shared<SoundSource> const& w, float volume, float pan, float speed, bool loop, bool isBgm) {
		if (!m_enabled || !w || !w->Valid()) return 0;
		ReclaimFinishedVoices();

		IXAudio2SourceVoice* voice = nullptr;
		if (FAILED(m_xaudio->CreateSourceVoice(&voice, &w->fmt))) return 0;

		XAUDIO2_BUFFER buf{};
		buf.AudioBytes = static_cast<UINT32>(w->pcm.size());
		buf.pAudioData = w->pcm.data();
		if (loop) {
			buf.LoopCount = XAUDIO2_LOOP_INFINITE;
		} else {
			buf.Flags = XAUDIO2_END_OF_STREAM;
		}

		voice->SetVolume(volume);
		if (speed > 0.f && speed != 1.f) {
			voice->SetFrequencyRatio(std::clamp(speed, XAUDIO2_MIN_FREQ_RATIO, XAUDIO2_DEFAULT_FREQ_RATIO));
		}
		if (pan != 0.f) {
			ApplyPan(voice, w->fmt.nChannels, pan);
		}
		if (FAILED(voice->SubmitSourceBuffer(&buf)) || (!m_paused && FAILED(voice->Start(0)))) {
			voice->DestroyVoice();
			return 0;
		}

		SoundHandle h = m_nextHandle++;
		m_voices.push_back({ h, voice, isBgm, w });
		return h;
	}

	SoundHandle Sound::Play(Shared<SoundSource> const& w, float volume, float pan, float speed) {
		assert(w);
		if (!m_enabled) return 0;
		auto key = w.ToWeak();
		auto iter = playingWavs.find(key);
		if (iter == playingWavs.end()) {
			auto r = playingWavs.emplace(std::move(key), Queue<SoundHandle>{});
			assert(r.second);
			r.first->second.Reserve(playConcurrentCount);
			iter = std::move(r.first);
		}
		auto& queue = iter->second;
		while (queue.Count() >= playConcurrentCount) {
			Stop(queue.Top());
			queue.Pop();
		}
		auto h = PlayDirect(w, volume, pan, speed);
		if (h != 0) {
			queue.Push(h);
		}
		return h;
	}

	SoundHandle Sound::PlayDirect(Shared<SoundSource> const& w, float volume, float pan, float speed) {
		assert(w);
		return StartVoice(w, volume, pan, speed, w->looping, false);
	}

	SoundHandle Sound::PlayBGM(Shared<SoundSource> const& w, float volume, float pan, float speed, bool loop) {
		StopBGM();
		if (!w) return 0;
		bgm.w = w.ToWeak();
		bgm.volume = volume;
		bgm.pan = pan;
		bgm.speed = speed;
		bgm.loop = loop;
		bgm.h = StartVoice(w, volume, pan, speed, loop, true);
		return bgm.h;
	}

	void Sound::StopBGM() {
		if (bgm.h != 0) {
			Stop(bgm.h);
		}
		bgm = {};
	}

	void Sound::SetBGMVolume(float v) {
		bgm.volume = v;
		if (bgm.h == 0) return;
		for (auto& av : m_voices) {
			if (av.h == bgm.h && av.voice) {
				av.voice->SetVolume(v);
				break;
			}
		}
	}

	void Sound::SetGlobalVolume(float v) {
		m_globalVolume = v;
		if (m_master) {
			m_master->SetVolume(v);
		}
	}

	void Sound::Stop(SoundHandle h) {
		if (h == 0) return;
		for (size_t i = 0; i < m_voices.size(); ++i) {
			if (m_voices[i].h == h) {
				if (m_voices[i].isBgm) bgm = {};
				if (m_voices[i].voice) {
					m_voices[i].voice->Stop(0);
					m_voices[i].voice->DestroyVoice();
				}
				m_voices.erase(m_voices.begin() + static_cast<ptrdiff_t>(i));
				return;
			}
		}
	}

	void Sound::StopAll(bool includeBGM) {
		size_t write = 0;
		for (size_t i = 0; i < m_voices.size(); ++i) {
			auto& av = m_voices[i];
			if (!includeBGM && av.isBgm) {
				m_voices[write++] = av;
			} else if (av.voice) {
				av.voice->Stop(0);
				av.voice->DestroyVoice();
			}
		}
		m_voices.resize(write);
		playingWavs.clear();
		if (includeBGM) {
			bgm = {};
		}
	}

	void Sound::SetPauseAll(bool b) {
		m_paused = b;
		for (auto& av : m_voices) {
			if (!av.voice) continue;
			if (b) av.voice->Stop(0);
			else av.voice->Start(0);
		}
	}

	unsigned int Sound::GetActiveVoiceCount() {
		if (!m_enabled) return 0;
		ReclaimFinishedVoices();
		return static_cast<unsigned int>(m_voices.size());
	}

} // namespace xx
