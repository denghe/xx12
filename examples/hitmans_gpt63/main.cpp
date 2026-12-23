#include "movie.h"
#include "gpu.h"
#include "xx_gamebase.h"
#include "xx_bmtext.h"
#include <cwchar>
#include <fstream>

// Every character drawn by the vector UI dialog. Rasterized once at 192 px so
// it stays sharp at any window scale.
static constexpr char kUiGlyphs[] = R"GLYPHS( !"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\]^_`abcdefghijklmnopqrstuvwxyz{|}~
·←↑→↓。一人仅任住作借停克关具典军况出击分动十单南卡双只各同向命回地坦基好始字存完小左开式得态意戏或战手择指按损控摇操敌方时明暂杆柄标格模步毁游火点状生用盘确移空经继续菜认说车返退选通道键鼠是否会保当前进度不？取消（），：)GLYPHS";

namespace {
using namespace xx;
namespace ui {
constexpr RGBA8 gold{ 255, 204, 78, 255 };
constexpr RGBA8 btnText{ 255, 249, 233, 255 };
constexpr RGBA8 muted{ 178, 172, 160, 255 };
constexpr RGBA8 panel{ 22, 20, 30, 245 };
constexpr RGBA8 line{ 118, 104, 78, 255 };
constexpr RGBA8 btnFill{ 44, 42, 58, 255 };
constexpr RGBA8 btnHover{ 62, 58, 80, 255 };
constexpr RGBA8 btnEdge{ 92, 86, 104, 255 };
}
struct Game final : GameBase, hit::Audio {
    hit::GpuFrame gpuFrame;
    Shared<BMFont> uiFont;
    // In-battle quit confirmation: Esc pauses and asks; default is Cancel.
    bool quitDialog{};
    int quitChoice{};
    bool escPrev{};
    bool dlgLeft{}, dlgRight{}, dlgConfirm{};
    bool dlgPadLeft{}, dlgPadRight{}, dlgPadConfirm{}, dlgPadCancel{};
    bool dlgMouseDown{};
    XY dlgLastMouse{};
    XY dlgLayoutSize{};
    float dlgLayoutScale{};
    BMText dlgTitle, dlgSub, dlgHint, dlgBtn[2];
    std::vector<hit::ButtonTarget> swfButtons;
    std::vector<hit::Clip*> swfButtonClips;
    int swfButtonFocus{};
    bool padUiMode{};
    bool padPrevA{}, padPrevLeft{}, padPrevRight{}, padPrevUp{}, padPrevDown{};
    XY lastMousePos{};
    bool lastMouseDown{};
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
        int windowScale=std::clamp(std::min(screenW/640,(screenH-96)/360),1,4);
        windowSize={640.f*windowScale,360.f*windowScale};
        clearColor={0,0,0,255};
        autoLoadSysFont=false;
        outputConfig.mode=xx::DXOutputMode::Auto;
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
        hit::init(dir/"assets", false);
        hit::snapshot();
        if (!hit::gpuInit()) { startupError="GPU renderer initialization failed"; running=false; return; }
        hit::releaseCpuArtData();
        uiFont=MakeShared<BMFont>();
        std::u32string glyphs;
        StringU8ToU32(glyphs,kUiGlyphs);
        uiFont->FillSystemFont(192,std::u32string_view{glyphs},L"Microsoft YaHei");
        uiDefaults.font=uiFont;
        lastUpdate=PlatformTime();
    }

    void buildDialogTexts() {
        if (!uiFont) return;
        float u=scale;
        float cx=windowSize.x*.5f, cy=windowSize.y*.5f;
        dlgTitle.SetEx(uiFont,"退出游戏？",{cx,cy-66.f*u},18.f*u,ui::gold,{0.5f,0.f});
        dlgSub.SetEx(uiFont,"当前关卡进度不会保存",{cx,cy-34.f*u},11.f*u,ui::muted,{0.5f,0.f});
        dlgBtn[0].SetEx(uiFont,"取消",{cx-78.f*u,cy+24.f*u},14.f*u,ui::btnText,{0.5f,0.5f});
        dlgBtn[1].SetEx(uiFont,"退出",{cx+78.f*u,cy+24.f*u},14.f*u,ui::btnText,{0.5f,0.5f});
        dlgHint.SetEx(uiFont,"A / D 或 ← / → 选择    Enter 确认    Esc 取消",{cx,cy+58.f*u},9.5f*u,ui::muted,{0.5f,0.f});
        dlgLayoutSize=windowSize;
        dlgLayoutScale=scale;
    }
    void OnResize(bool modeChanged_) override {
        hit::gpuEnsureTargets(int(windowSize.x),int(windowSize.y),gpuFrame.maskCount);
        if (quitDialog) buildDialogTexts();
    }
    void openQuitDialog() {
        quitDialog=true;
        quitChoice=0; // default: Cancel
        dlgMouseDown=bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
        dlgLastMouse=mousePos;
        auto key=[&](int k){ return bool(keyboard[k]); };
        dlgLeft=key('A') || key(GLFW_KEY_LEFT);
        dlgRight=key('D') || key(GLFW_KEY_RIGHT);
        dlgConfirm=key(GLFW_KEY_ENTER) || key(GLFW_KEY_KP_ENTER) || key(GLFW_KEY_SPACE);
        dlgPadLeft=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_LEFT] || joy.axes[GLFW_GAMEPAD_AXIS_LEFT_X]<-0.5f;
        dlgPadRight=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT] || joy.axes[GLFW_GAMEPAD_AXIS_LEFT_X]>0.5f;
        dlgPadConfirm=joy.btns[GLFW_GAMEPAD_BUTTON_A];
        dlgPadCancel=joy.btns[GLFW_GAMEPAD_BUTTON_B];
        buildDialogTexts();
        lastUpdate=PlatformTime();
    }
    void closeQuitDialog() {
        quitDialog=false;
        lastUpdate=PlatformTime();
    }
    void updateQuitDialog(bool escPressed) {
        if (windowSize.x!=dlgLayoutSize.x || windowSize.y!=dlgLayoutSize.y || scale!=dlgLayoutScale) buildDialogTexts();
        float u=scale;
        float cx=windowSize.x*.5f, cy=windowSize.y*.5f;
        auto inButton=[&](int i,XY p) {
            float dx=(p.x-cx)/u, dy=(p.y-cy)/u;
            float x0=i==0?-142.f:14.f;
            return dx>=x0 && dx<x0+128.f && dy>=4.f && dy<44.f;
        };
        auto key=[&](int k){ return bool(keyboard[k]); };
        bool kbLeft=key('A') || key(GLFW_KEY_LEFT);
        bool kbRight=key('D') || key(GLFW_KEY_RIGHT);
        bool kbConfirm=key(GLFW_KEY_ENTER) || key(GLFW_KEY_KP_ENTER) || key(GLFW_KEY_SPACE);
        bool leftEdge=kbLeft && !dlgLeft, rightEdge=kbRight && !dlgRight, confirmEdge=kbConfirm && !dlgConfirm;
        dlgLeft=kbLeft; dlgRight=kbRight; dlgConfirm=kbConfirm;
        bool padLeft=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_LEFT] || joy.axes[GLFW_GAMEPAD_AXIS_LEFT_X]<-0.5f;
        bool padRight=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT] || joy.axes[GLFW_GAMEPAD_AXIS_LEFT_X]>0.5f;
        bool padConfirm=joy.btns[GLFW_GAMEPAD_BUTTON_A];
        bool padCancel=joy.btns[GLFW_GAMEPAD_BUTTON_B];
        bool padLeftEdge=padLeft && !dlgPadLeft, padRightEdge=padRight && !dlgPadRight;
        bool padConfirmEdge=padConfirm && !dlgPadConfirm, padCancelEdge=padCancel && !dlgPadCancel;
        dlgPadLeft=padLeft; dlgPadRight=padRight; dlgPadConfirm=padConfirm; dlgPadCancel=padCancel;
        int hovered=-1;
        if (inButton(0,mousePos)) hovered=0;
        if (inButton(1,mousePos)) hovered=1;
        if (mousePos!=dlgLastMouse && hovered>=0) quitChoice=hovered;
        dlgLastMouse=mousePos;
        bool mdown=bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
        bool clicked=!mdown && dlgMouseDown && hovered>=0;
        dlgMouseDown=mdown;
        if (escPressed || padCancelEdge) { closeQuitDialog(); return; }
        if (leftEdge || padLeftEdge) quitChoice=0;
        if (rightEdge || padRightEdge) quitChoice=1;
        int activate=clicked ? hovered : ((confirmEdge || padConfirmEdge) ? quitChoice : -1);
        if (activate==1) { running=false; return; }
        if (activate==0) closeQuitDialog();
    }
    void drawQuitDialog() {
        float u=scale;
        float cx=windowSize.x*.5f, cy=windowSize.y*.5f;
        Quad().DrawRoundRect({0.f,0.f},{windowSize.x,windowSize.y},0.f,{0,0,0,150},0.f,{},{0.f,0.f});
        Quad().DrawRoundRect({cx-190.f*u,cy-90.f*u},{380.f*u,180.f*u},10.f*u,ui::panel,2.f*u,ui::line,{0.f,0.f});
        for (int i=0;i<2;++i) {
            bool on=quitChoice==i;
            float bx=i==0?-142.f:14.f;
            Quad().DrawRoundRect({cx+bx*u,cy+4.f*u},{128.f*u,40.f*u},6.f*u,
                on?ui::btnHover:ui::btnFill,(on?2.5f:1.f)*u,on?ui::gold:ui::btnEdge,{0.f,0.f});
        }
        dlgTitle.DrawCached();
        dlgSub.DrawCached();
        dlgBtn[0].DrawCached();
        dlgBtn[1].DrawCached();
        dlgHint.DrawCached();
    }
    void Update() override {
        bool escDown=bool(keyboard[GLFW_KEY_ESCAPE]) || bool(joy.btns[GLFW_GAMEPAD_BUTTON_START]);
        bool escPressed=escDown && !escPrev;
        escPrev=escDown;
        hit::gamepadAttackBoost=joy.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER]>0.5f
            && joy.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER]>0.5f;
        if (limit>0 && time>=limit) { running=false; return; }
        if (quitDialog) {
            updateQuitDialog(escPressed);
            lastUpdate=PlatformTime();
            return;
        }
        bool inBattle=hit::root.obj && !hit::root.obj->removed && hit::root.obj->frame==3;
        if (inBattle) {
            if (escPressed) { openQuitDialog(); return; }
        } else if (escDown) { running=false; return; }
        auto pos=mousePos/scale-size_2+designSize*.5f;
        bool padA=bool(joy.btns[GLFW_GAMEPAD_BUTTON_A]);
        float navAxesX=joy.axes[GLFW_GAMEPAD_AXIS_LEFT_X],navAxesY=joy.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
        bool padNavLeft=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_LEFT] || navAxesX<-0.5f;
        bool padNavRight=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT] || navAxesX>0.5f;
        bool padNavUp=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_UP] || navAxesY<-0.5f;
        bool padNavDown=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_DOWN] || navAxesY>0.5f;
        bool padNavLeftEdge=padNavLeft && !padPrevLeft;
        bool padNavRightEdge=padNavRight && !padPrevRight;
        bool padNavUpEdge=padNavUp && !padPrevUp;
        bool padNavDownEdge=padNavDown && !padPrevDown;
        bool padAEdge=padA && !padPrevA;
        padPrevA=padA; padPrevLeft=padNavLeft; padPrevRight=padNavRight;
        padPrevUp=padNavUp; padPrevDown=padNavDown;
        bool usePadPointer=false;
        if (!inBattle) {
            hit::buttons(swfButtons);
            // Promo/store buttons in the original only open external URLs in a
            // browser; they are inert in this port, so skip them for pad focus.
            std::erase_if(swfButtons,[](hit::ButtonTarget const& b) {
                switch (b.pressAction) {
                case 1: case 4: case 5: case 19: case 25: case 26: case 27: return true;
                default: return false;
                }
            });
            std::sort(swfButtons.begin(),swfButtons.end(),[](hit::ButtonTarget const& a,hit::ButtonTarget const& b) {
                double ay=(a.bounds.y+a.bounds.b)*0.5,by=(b.bounds.y+b.bounds.b)*0.5;
                if (std::abs(ay-by)>1.0) return ay<by;
                return (a.bounds.x+a.bounds.r)<(b.bounds.x+b.bounds.r);
            });
            bool changed=swfButtons.size()!=swfButtonClips.size();
            if (!changed) for (size_t i=0;i<swfButtons.size();++i)
                if (swfButtons[i].clip!=swfButtonClips[i]) { changed=true; break; }
            if (changed) {
                swfButtonClips.clear();
                for (auto const& b:swfButtons) swfButtonClips.push_back(b.clip);
                swfButtonFocus=0;
            }
            bool mouseActivity=std::abs(mousePos.x-lastMousePos.x)>1.f || std::abs(mousePos.y-lastMousePos.y)>1.f
                || bool(mouse[GLFW_MOUSE_BUTTON_LEFT])!=lastMouseDown;
            lastMousePos=mousePos;
            lastMouseDown=bool(mouse[GLFW_MOUSE_BUTTON_LEFT]);
            if (mouseActivity) padUiMode=false;
            bool padNavigate=padNavLeftEdge || padNavRightEdge || padNavUpEdge || padNavDownEdge;
            if (!swfButtons.empty() && (padNavigate || padAEdge)) padUiMode=true;
            if (!swfButtons.empty() && padUiMode) {
                int n=int(swfButtons.size());
                if (swfButtonFocus<0 || swfButtonFocus>=n) swfButtonFocus=0;
                int dx=0,dy=0;
                if (padNavLeftEdge) dx=-1;
                else if (padNavRightEdge) dx=1;
                else if (padNavUpEdge) dy=-1;
                else if (padNavDownEdge) dy=1;
                if (dx || dy) {
                    auto const& cur=swfButtons[swfButtonFocus];
                    double cx=(cur.bounds.x+cur.bounds.r)*0.5,cy=(cur.bounds.y+cur.bounds.b)*0.5;
                    int best=-1;
                    double bestScore=1e30;
                    for (int i=0;i<n;++i) {
                        if (i==swfButtonFocus) continue;
                        auto const& cand=swfButtons[i];
                        double ex=(cand.bounds.x+cand.bounds.r)*0.5-cx;
                        double ey=(cand.bounds.y+cand.bounds.b)*0.5-cy;
                        double along=ex*dx+ey*dy;
                        if (along<=0.5) continue;
                        double perp=std::abs(ex*dy-ey*dx);
                        double score=perp*4.0+along;
                        if (score<bestScore) { bestScore=score; best=i; }
                    }
                    if (best<0) best=(dx>0 || dy>0)?(swfButtonFocus+1)%n:(swfButtonFocus+n-1)%n;
                    swfButtonFocus=best;
                }
                auto const& target=swfButtons[swfButtonFocus];
                hit::pointer(target.centerX,target.centerY,padA);
                usePadPointer=true;
            }
        }
        if (!usePadPointer) hit::pointer(pos.x,pos.y,mouse[GLFW_MOUSE_BUTTON_LEFT]);
        float lx=joy.axes[GLFW_GAMEPAD_AXIS_LEFT_X],ly=joy.axes[GLFW_GAMEPAD_AXIS_LEFT_Y];
        constexpr float padDeadzone=0.35f;
        bool padLeft=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_LEFT] || lx<-padDeadzone;
        bool padRight=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT] || lx>padDeadzone;
        bool padUp=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_UP] || ly<-padDeadzone;
        bool padDown=joy.btns[GLFW_GAMEPAD_BUTTON_DPAD_DOWN] || ly>padDeadzone;
        hit::keys[37]=keyboard[GLFW_KEY_LEFT] || padLeft;
        hit::keys[38]=keyboard[GLFW_KEY_UP] || padUp;
        hit::keys[39]=keyboard[GLFW_KEY_RIGHT] || padRight;
        hit::keys[40]=keyboard[GLFW_KEY_DOWN] || padDown;
        hit::keys[65]=keyboard[65] || bool(joy.btns[GLFW_GAMEPAD_BUTTON_A]);
        hit::keys[83]=keyboard[83] || bool(joy.btns[GLFW_GAMEPAD_BUTTON_X]);
        hit::keys[81]=keyboard[81];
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
        hit::collectGpuFrame(std::clamp(alpha, 0.f, 1.f), gpuFrame);
        hit::gpuEnsureTargets(int(windowSize.x),int(windowSize.y),gpuFrame.maskCount);
    }
    void Draw() override {
        hit::gpuSubmit(gpuFrame,windowSize.x,windowSize.y,scale);
        if (quitDialog) drawQuitDialog();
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
