#include "movie.h"
#include "xx_gamebase.h"
#include <cwchar>
#include <fstream>

namespace {
using namespace xx;
struct Game final : GameBase, hit::Audio {
    Texture stage;
    UINT mipLevels{};
    hit::UpdateClock clock;
    double lastUpdate{};
    uint64_t fixedUpdates{};
    float limit{};
    std::ofstream trace;
    std::unordered_map<int,Shared<SoundSource>> sounds;
    struct Voice { hit::Clip* owner; IXAudio2SourceVoice* voice; float gain; };
    std::vector<Voice> active;
    Microsoft::WRL::ComPtr<IXAudio2> engine;
    IXAudio2MasteringVoice* master{};
    XAUDIO2_VOICE_DETAILS output{};

    void channels(IXAudio2SourceVoice* voice,float left,float right) {
        if (output.InputChannels<2) return;
        XAUDIO2_VOICE_DETAILS fmt; voice->GetVoiceDetails(&fmt);
        std::vector<float> matrix(output.InputChannels*fmt.InputChannels);
        matrix[0]=left;
        matrix[fmt.InputChannels+(fmt.InputChannels>1)]=right;
        voice->SetOutputMatrix(master,fmt.InputChannels,output.InputChannels,matrix.data());
    }

    // AVM1 Sound.setVolume and setPan change a voice while it is playing.
    // Keep the two music stems running, including the muted one.
    void adjust(hit::Clip* owner) override {
        for (auto const& v:active) if (owner==v.owner) {
            v.voice->SetVolume(v.gain*std::max(0,owner->volume)*.01f);
            float pan=std::clamp(owner->pan*.01f,-1.f,1.f);
            channels(v.voice,std::min(1.f,1-pan),std::min(1.f,1+pan));
        }
    }
    void start(hit::Clip* owner,hit::SoundEvent e) override {
        if (!master) return;
        auto& data=sounds[e.id];
        if (!data) data=TryLoadSoundSource("assets/audio/"+std::to_string(e.id)+".opus");
        if (!data) return;
        IXAudio2SourceVoice* source{};
        if (FAILED(engine->CreateSourceVoice(&source,&data->fmt))) return;
        XAUDIO2_BUFFER buf{};
        buf.AudioBytes=UINT(data->pcm.size()); buf.pAudioData=data->pcm.data();
        buf.Flags=XAUDIO2_END_OF_STREAM;
        if (e.end) buf.PlayLength=std::min(buf.AudioBytes/data->fmt.nBlockAlign,UINT(e.end*double(data->fmt.nSamplesPerSec)/44100));
        buf.LoopCount=e.loops>255?XAUDIO2_LOOP_INFINITE:std::max(0,e.loops-1);
        if (FAILED(source->SubmitSourceBuffer(&buf))) { source->DestroyVoice(); return; }
        active.push_back({owner,source,e.volume/32768.f});
        if (owner) adjust(owner);
        else if (e.right>=0 && output.InputChannels>=2) channels(source,active.back().gain,e.right/32768.f);
        else source->SetVolume(active.back().gain);
        source->Start();
    }
    void stop(hit::Clip* owner) override {
        std::erase_if(active,[&](Voice& v) {
            XAUDIO2_VOICE_STATE state{}; v.voice->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);
            if (state.BuffersQueued && (!owner || v.owner!=owner)) return false;
            v.voice->DestroyVoice(); return true;
        });
    }
    void stopAll() override {
        for (auto v:active) v.voice->DestroyVoice();
        active.clear();
    }
    ~Game() override { hit::audio=nullptr; stopAll(); if (master) master->DestroyVoice(); }
    void Init() override {
        title="Dad 'n Me";
        designSize={640,480};
        int screenW=GetSystemMetrics(SM_CXSCREEN),screenH=GetSystemMetrics(SM_CYSCREEN);
        int windowScale=std::clamp(std::min(screenW/640,(screenH-96)/480),1,4);
        windowSize=designSize*float(windowScale);
        clearColor={0,0,0,255};
        outputConfig.vsync=true;
        outputConfig.maxFrameRate=0.f; // No engine-side cap; VSync is the only presentation limiter.
    }
    void GfxInit() override {
        if (SUCCEEDED(XAudio2Create(&engine)) && SUCCEEDED(engine->CreateMasteringVoice(&master))) master->GetVoiceDetails(&output);
        hit::audio=this;
        wchar_t path[32768]; GetModuleFileNameW(nullptr,path,32768);
        auto dir=std::filesystem::path(path).parent_path();
        auto utf8=dir.generic_u8string();
        SearchPathAdd({reinterpret_cast<char const*>(utf8.data()),utf8.size()},true);
        // Decode both layers before either music voice starts.
        if (master) for (int id:{41,42}) sounds[id]=TryLoadSoundSource("assets/audio/"+std::to_string(id)+".opus");
        hit::init(dir/"assets");
        hit::snapshot();
        hit::render();
        mipLevels=std::bit_width(UINT(std::max(hit::renderWidth,hit::renderHeight)));
        stage=xx::LoadTexture(hit::pixels,hit::renderWidth,hit::renderHeight,TextureFormat::RGBA8,mipLevels);
        stage.SetParm(TextureFilter::Linear);
        lastUpdate=PlatformTime();
    }
    void Update() override {
        if (keyboard[GLFW_KEY_ESCAPE] || (limit>0 && time>=limit)) { running=false; return; }
        auto pos=mousePos/scale-size_2+designSize*.5f;
        hit::pointer(pos.x,pos.y,mouse[GLFW_MOUSE_BUTTON_LEFT]);
        hit::keys[37]=keyboard[GLFW_KEY_LEFT]; hit::keys[38]=keyboard[GLFW_KEY_UP];
        hit::keys[39]=keyboard[GLFW_KEY_RIGHT]; hit::keys[40]=keyboard[GLFW_KEY_DOWN];
        for (int k:{65,83,81}) hit::keys[k]=keyboard[k];
        auto now=PlatformTime();
        int steps=clock.advance(now-lastUpdate);
        lastUpdate=now;
        for (int i=0;i<steps;++i) {
            ++fixedUpdates;
            // Four 120 Hz presentation updates share one original 30 Hz
            // script tick. The interpolated render below fills the motion
            // between those script states without changing game speed.
            if (hit::tick120()) {
                if (trace.is_open()) {
                    auto d=get(hit::game,"dude1");
                    trace<<time<<' '<<hit::root.obj->frame<<' '<<get(d,"x").str()<<' '<<get(d,"y").str()
                         <<' '<<get(d,"_currentframe").str()<<' '<<get(hit::game,"combo_count").str()<<' '<<active.size()<<'\n';
                }
                stop(nullptr);
            }
        }
        float alpha = float(fixedUpdates % hit::movieSteps) / hit::movieSteps;
        hit::render(std::clamp(alpha, 0.f, 1.f));
        stage.texture.Upload(hit::pixels,hit::renderWidth*4);
        stage.TryGenerateMipmap(mipLevels);
    }
    void Draw() override {
        Quad().Draw(&stage,stage.Rect(),windowSize*.5f,.5f,scale/float(hit::renderScale));
    }
};
}
int WINAPI wWinMain(HINSTANCE,HINSTANCE,PWSTR args,int) {
    xx::LogInit(); auto guard=xx::MakeScopeGuard(xx::LogShutdown);
    Game g;
    if (std::wcsstr(args,L"--trace-state")) g.trace.open("hitmans-trace.txt");
    if (auto p=std::wcsstr(args,L"--seconds")) {
        p+=9;
        p+=std::wcsspn(p,L" \t\"");
        g.limit=std::wcstof(p,nullptr);
    }
    return g.Run();
}
