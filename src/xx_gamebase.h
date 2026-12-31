#pragma once
#include "xx_dx12.h"
#include "xx_platform.h"
#include "xx_string.h"
#include "xx_gamepad.h"
#include "xx_grid2dbox.h"
#include "xx_node.h"
#include "xx_ui_defaults.h"
#include "xx_ui_utils.h"
#include "xx_bmfont.h"
#include "xx_input.h"
#include "xx_sound.h"
#include "xx_shader_quad.h"
#include "xx_shader_quad_simple.h"
#include "xx_shader_quad_golden_rays.h"
#include "xx_shader_crt.h"
#include "xx_shader_fill_gap.h"
#include "xx_shader_shock_wave.h"
#include "xx_shader_quad_light.h"
#include "xx_shader_spine.h"
#include "xx_shader_texvert.h"
#include "xx_shader_line.h"
#include "xx_shader_numbers.h"
#include "xx_shader_hpbar.h"
#include "xx_shader_tiled.h"
// ...

namespace xx {

    // Defined in xx_console.h; included there (and by xx.h) so that this header stays
    // free of UI dependencies: xx_ui_scale9.h includes this file, and xx_console.h
    // needs xx_ui_logview.h -> xx_ui_scale9.h.
    struct Console;

    struct GameBase {
        inline static struct GameBase* instance{};

        GameBase(GameBase const&) = delete;
        GameBase& operator=(GameBase const&) = delete;
        GameBase();
        virtual ~GameBase();

        // Override these callbacks as needed.
        virtual void Init() {}
        virtual void GfxInit() {}
        virtual void Update() {}
        // Update logic and layout before this optional rendering phase.
        virtual void Draw() {}
        virtual void Delay() {}
        virtual void Stat() {}
        virtual void OnResize(bool modeChanged_) {}
        virtual void OnFocus(bool focused_) {}
        // Discrete game input after shortcuts and UI dispatch. Polling remains available.
        // mousePos is in physical client pixels. Up pairs with a game down; cancellation
        // ends all outstanding game presses without turning them into clicks.
        virtual void OnKeyDown(int32_t key, int32_t mods, bool repeat) {}
        virtual void OnMouseMove() {}
        virtual void OnMouseDown(int32_t button, int32_t mods) {}
        virtual void OnMouseUp(int32_t button) {}
        virtual void OnMouseCancel() {}
        virtual void OnMouseLeave() {}
        virtual void OnMouseWheel(double xoffset, double yoffset) {} // raw offsets per event; positive is left/up
        virtual void OnSoundDeviceReset() {}
        virtual void OnExit() {}


        XY minSize{ 384, 216 };								// Default minimum client size; can be initialized by the user.
        std::string title{ "game" };					// Window title; can be initialized by the user.
        XY designSize{ 1920, 1080 };						// Design resolution; can be initialized by the user.
        XY windowSize{ designSize };						// Physical resolution; can be initialized by the user.
        bool hiddenWindow{};                                // Create the main window without showing it (silent/headless runs).
        XY worldMinXY{}, worldMaxXY{};						// Node world bounds: worldMinXY = (0, 0), worldMaxXY = windowSize (top-left origin, Y down).
        XY size{};								            // actual design size
        XY size_2{};								        // center pos
        float scale{};										// Base scale: actual design size * base scale = physical resolution.

        DXOutputConfig outputConfig;                    // initial presentation settings
        RGBA8 clearColor{};									// for glClearColor
        //BlendState blendDefault{ BlendFactor::SrcAlpha, BlendFactor::OneMinusSrcAlpha, BlendOp::Add };
		BlendState blendDefault{ BlendFactor::One, BlendFactor::OneMinusSrcAlpha, BlendOp::Add };            // premultiplied alpha
        BlendState blend{ blendDefault };

        float time{}, delta{};								// Typically used for UI logic.
        int32_t drawVerts{}, drawCall{}, drawFPS{};			// counters
        float drawFPSTimePool{};							// Time accumulator for calculating drawFPS.

        float masterVolume{ 1.f };							// Read-only to callers; change via SetMasterVolume().
        float audioVolume{ 1.f };                           // Read-only to callers; change via SetAudioVolume().
        float musicVolume{ 0.5f };                          // Read-only to callers; change via SetMusicVolume().

        XY mousePos{};
        bool mouseInWindow{};
        std::array<BtnState, GLFW_MOUSE_BUTTON_LAST + 1 + 4> mouse{};	// +4 for wheel up, down, left, right
        std::array<float, 4> wheelTimeouts{};				// Mouse wheel timeouts.
        std::array<BtnState, GLFW_KEY_LAST + 1> keyboard{};
        List<JoyState> joys;
        JoyState joy;										// Combined state of all joysticks for convenient access in single-player games.

        bool running{};										// Set to false to quit the application.
        // Filled when startup stops before the game loop. Applications can
        // show this text in a native error dialog for GUI builds.
        std::string startupError;
        std::string startupStage;
        bool imeDisabled{};									// Set to true by DisableIME().

        bool focused{};										// Read-only to callers.
        bool isFullScreen{};								// Read-only to callers.
        bool isBorderless{};								// Read-only to callers.
        bool minimized{};									// Read-only to callers.

		bool mute{};										// Read-only to callers; change via SetMute().

        bool isResizing{};
#if 0
        bool isAMDCard{};                                   // for ATI graphics card bug fix
#endif
        bool autoFullScreen{};
        bool autoLoadSysFont{ true };                       // Auto-build default system BMFont before GfxInit().
        std::u32string sysFontChars;                        // Characters baked into the default system BMFont (replaceable/appendable before GfxInit()).

        UIDefaults uiDefaults{};
        Weak<Node> uiHandler;
        Weak<MouseEventHandlerNode> uiKeyboardHandler;
        Weak<Node> uiKeyboardRoot;
        uint64_t uiKeyboardFocusVersion{};
        Grid2dBox uiGrid;
        List<Weak<Node>> uiAutoUpdates;
        List<Weak<Node>> uiLayoutUpdates;
        List<Weak<Node>> uiModalStack;
        ColorPickerFrames uiColorPickerFrames;              // Initialized before GfxInit; can be packed with other UI frames.
        Frame uiCursor;                                     // Reset to the arrow before UI updates; when tex is non-null, hide the system cursor and draw this frame.
        Frame uiCursor_arrow, uiCursor_hand, uiCursor_crosshair, uiCursor_move;
        bool uiCursorVisible{ true };                       // False hides both the system and software cursors.
        float uiCursorScale{ 1.f };                         // Extra multiplier applied when drawing the software cursor.
        void InitDefaultCursors();                          // Optional, call in GfxInit or supply custom frames.
        Frame whiteTex;

        Shader* shader{};

        Sound sound;
        Shared<SoundSource> focusSound{}; // Optional feedback when a UI control gains pointer focus.

        std::string rootPath;
        std::vector<std::string> searchPaths;
        std::filesystem::path tmpPath;
		List<float> tmpFloats;		                        // Temporary storage for loading Ogg Opus data.

        List<std::function<void()>> delayUpdates;		    // Callbacks to run after Update and ShaderEnd().

        SystemWindow* wnd{};
        bool rendererReady{}, callbacksReady{}, inLoop{};
        bool pendingResize{}, pendingModeChange{}, timerPeriodActive{};
        int pendingWidth{}, pendingHeight{};
        void ApplyPendingWindowResize();
#ifdef WIN32
        void* eventForDelay{};
#endif

        List<ZNode> viewDrawScratch;                        // Shared by clipped views during layout.
        List<ZNode> tmpZNodes;	                            // Temporary storage for sorting the node tree.
		List<Weak<MouseEventHandlerNode>> tmpWNodes;	    // Temporary storage for traversing the node tree during event handling.

        // Convenience function for drawing a subtree from its root node.
        void DrawNode(Node* tar) {
            FillZNodes(tmpZNodes, tar);
            OrderByZDrawAndClear(tmpZNodes);
        }

        // Embedded resources.
        struct {
            Texture png_numbers;
        } embed;

        void ExecuteDelayUpdates();
        void DisableIME();  // call before Run if needed


        // In-game console overlay, drawn above the current scene.
        // Press Ctrl+Shift+Tab to show / hide it; assign console->onCommand to handle input lines.
        // GameBase::Cout*, the global xx::Cout family and xx::LogError all write into it.
        Shared<Console> console;
        int32_t consoleToggleKey{ GLFW_KEY_TAB };              // 0 disables the shortcut
        int32_t consoleToggleMods{ GLFW_MOD_CONTROL | GLFW_MOD_SHIFT };
        bool consoleToggleDown{};                              // the shortcut key is currently held
        // Set any shortcut to 0 to disable it. Windows reserves F12 for the debugger.
        int32_t defaultVSyncKey{ GLFW_KEY_F7 };
        int32_t defaultCaptureKey{ GLFW_KEY_F8 };
        int32_t defaultFPSKey{ GLFW_KEY_F9 };
        int32_t defaultFrameLimitKey{ GLFW_KEY_F10 };
        int32_t defaultHDRKey{ GLFW_KEY_F11 };
        bool captureRequested{};                               // set on key press, consumed before DXPresent()
        bool captureCopyToClipboard{ true };                   // F8 screenshot also publishes to the clipboard when true
        bool reportOutputChange{};                             // report the actual mode after DXRefreshOutput()
        bool showFPS{};                                        // FPS, HDR, VSync and frame limit, toggled by F9.

        void ShowConsole();
        void HideConsole();
        void ToggleConsole();

        // Console output: stdout plus the in-game console. Null bytes are replaced with '^'.
        template<typename...Args>
        void Cout(Args const& ...args) {
            std::string s;
            Append(s, args...);
            ConsoleWrite(s);
        }

        // Cout + endl
        template<typename...Args>
        void CoutN(Args const& ...args) {
            Cout(args...);
            ConsoleWrite("\n");
        }

        // Cout + format string ({0}, {1}, ... refer to the arguments) + args
        template<typename...Args>
        void CoutFormat(char const* const& format, Args const& ...args) {
            std::string s;
            AppendFormat(s, format, args...);
            ConsoleWrite(s);
        }

        // CoutFormat + endl
        template<typename...Args>
        void CoutNFormat(char const* const& format, Args const& ...args) {
            CoutFormat(format, args...);
            ConsoleWrite("\n");
        }


        // Convert a directory to the search-path format.
        static std::string ToSearchPath(std::string_view dir);

        // Add a directory to searchPaths, resolving relative paths against rootPath.
        void SearchPathAdd(std::string_view dir, bool insertToFront = false);

        // Resolve a file name to a full path using the search paths.
        std::string GetFullPath(std::string_view fn, bool fnIsFileName = true);

        // Read all file data using a full path.
        Data LoadFileDataWithFullPath(std::string_view fp);

        // Resolve the file name and return the complete file contents.
        Data LoadFileData(std::string_view fn);

        // Decompress automatically when needed.
        Data LoadDataFromData(uint8_t const* buf, size_t len);
        Data LoadDataFromData(Span d);

        // Decompress automatically when needed.
        Shared<Texture> LoadTextureFromData(void* buf_, size_t len_, bool pngAutoPremultiplyAlpl_a = true);
        Shared<Texture> LoadTextureFromData(Span d, bool pngAutoPremultiplyAlpla_ = true);

        Shared<Texture> LoadTexture(std::string_view fn_, bool pngAutoPremultiplyAlpla_ = true);
        Frame TryLoadFrame(std::string_view fn_, bool pngAutoPremultiplyAlpha_ = true);

#if 0
		void FixAMDGraphicsCardBugs();
#endif
        void ResizeCalc();  // Recalculate layout after a window resize.
        void SetWindowSize(XY siz); // for framebuffer only
        void Viewport();
        void Clear(RGBA8 c);
        void SetDefaultClearColor(RGBA8 c = {});
        void BlendFunc(BlendState const& state);
        void BlendFunc();
        void SetBlendPremultipliedAlpha(bool e_ = true);
        void SetDefaultBlendPremultipliedAlpha(bool e_ = true);

        // internal funcs
		void HandleMouseMove(XY mp_);
        void HandleMouseButtonPressed(int32_t idx, int32_t mods = 0);
        void HandleMouseButtonReleased(int32_t idx);
        void HandleMouseCancel();
        void HandleMouseLeave();
        bool GameInputBlocked() const;
        void HandleMouseWheel(double xoffset, double yoffset);
        void HandleKeyboardPressed(int32_t idx);
        void HandleKeyboardReleased(int32_t idx);
        void SetUIKeyboardHandler(Weak<MouseEventHandlerNode> handler_);
        Shared<MouseEventHandlerNode> GetUIKeyboardHandler();
        void PushUIModal(Weak<Node> node_);
        void RemoveUIModal(Node const* node_);
        bool IsUIInputAllowed(Node const* node_) const;
        // Topmost parent for overlays in this input scope. Null if the owner cannot receive input.
        Node* GetUIInputRoot(Node* owner) const;
        bool IsUIHoverAllowed(Node const* node_) const;
        // Suspend reuse across layout and virtual callbacks, including nested calls.
        struct UIHoverCacheSuspension {
            explicit UIHoverCacheSuspension(GameBase& game_);
            ~UIHoverCacheSuspension();
            UIHoverCacheSuspension(UIHoverCacheSuspension const&) = delete;
            UIHoverCacheSuspension& operator=(UIHoverCacheSuspension const&) = delete;
        private:
            GameBase& game;
            bool enabled;
        };
        void HandleKey(int32_t key_, int32_t action_, int32_t mods_);
        void HandleChar(char32_t c_);
        void HandleJoystickConnected(int jid);
        void HandleJoystickDisconnected(int jid);
        void UpdateUI();
        // Safe without a renderer. Also called before input dispatch and after user Update.
        // In custom loops, call after UI mutations to finalize clipped draw lists before drawing.
        void UpdateUILayout();
        void BaseUpdate();

        void SetMousePointerVisible(bool visible_);
        // Set client size limits and enlarge an undersized window. Omitted size uses designSize.
        // Call after window creation (e.g. GfxInit).
        void SetMinimumWindowSize(XY size_ = {});
        void SetFullScreenMode(XY size_ = {});
        void SetWindowMode(XY size_ = {});
        void SetBorderlessMode(bool b = true);
        void SleepSecs(double secs);    // example: SleepSecs(cDelta - (xx::PlatformTime() - time));


        // Supports Opus and WAV files.
        Shared<SoundSource> LoadSoundSource(std::string_view fn, bool looping = false);
        Shared<SoundSource> LoadSoundSourceFromData(uint8_t* buf, size_t len, bool looping = false);
        Shared<SoundSource> LoadSoundSourceFromData(Span data_, bool looping = false);
        Shared<SoundSource> TryLoadSoundSource(std::string_view fn, bool looping = false);
        unsigned int GetActiveVoiceCount();
        SoundHandle PlayAudio(Shared<SoundSource> const& ss_, float volume_ = 1.f, float pan_ = 0.f, float speed_ = 1.f);
        SoundHandle PlayMusic(Shared<SoundSource> const& ss_, float volume_ = 1.f, float pan_ = 0.f, float speed_ = 1.f, bool loop_ = true);
        void SetMasterVolume(float v_);  // global volume control, 0~1
        void SetAudioVolume(float v_);   // Volume multiplier used by PlayAudio().
        void SetMusicVolume(float v_);   // Volume multiplier used by PlayMusic().
        void SetMute(bool m_);


        int32_t Run();
        void Loop(bool fromEvent);

        template<typename ST>
        ST& ShaderBegin(ST& s) {
            if (shader != &s) {
                ShaderEnd();
                s.Begin();
                shader = &s;
            }
            return s;
        }
        void ShaderEnd();

        Shader_Quad shaderQuad;     // default uber shader
        Shader_Quad& Quad() { return ShaderBegin(shaderQuad); }

        Shader_QuadSimple shaderQuadSimple;
        Shader_QuadSimple& QuadSimple() { return ShaderBegin(shaderQuadSimple); }

        Shader_QuadGoldenRays shaderQuadGoldenRays;
        Shader_QuadGoldenRays& QuadGoldenRays() { return ShaderBegin(shaderQuadGoldenRays); }

        Shader_CRT shaderCRT;
        Shader_CRT& CRT() { return ShaderBegin(shaderCRT); }

        Shader_FillGap shaderFillGap;
        Shader_FillGap& FillGap() { return ShaderBegin(shaderFillGap); }

        Shader_ShockWave shaderShockWave;
        Shader_ShockWave& ShockWave() { return ShaderBegin(shaderShockWave); }

        Shader_QuadLight shaderQuadLight;
        Shader_QuadLight& QuadLight() { return ShaderBegin(shaderQuadLight); }

        Shader_Spine shaderSpine;
        Shader_Spine& Spine() { return ShaderBegin(shaderSpine); }

        Shader_TexVert shaderTexVert;
        Shader_TexVert& TexVert() { return ShaderBegin(shaderTexVert); }

        Shader_Line shaderLine;
        Shader_Line& Line() { return ShaderBegin(shaderLine); }

        Shader_Numbers shaderNumbers;
        Shader_Numbers& Numbers() { return ShaderBegin(shaderNumbers); }

        Shader_HPBar shaderHPBar;
        Shader_HPBar& HPBar() { return ShaderBegin(shaderHPBar); }

        Shader_Tiled shaderTiled;
        Shader_Tiled& Tiled() { return ShaderBegin(shaderTiled); }

        Shader_TiledEx shaderTiledEx;
        Shader_TiledEx& TiledEx() { return ShaderBegin(shaderTiledEx); }
        // ...

    private:
        float resumeFrameRate{ 120.f }; // F10 restores the last active cap, including a custom startup rate.
        struct FPSOverlay;
        std::unique_ptr<FPSOverlay> fpsOverlay;
        void UpdateFPSOverlay();
        void DrawFPSOverlay();
        bool updatingUILayout{};
        friend struct Node;
        List<Weak<Node>> uiWindowParents;
        void CollectUIMouseTargets();
        void CancelUIMouseHandler();
        uint32_t gameMouseButtons{};
        void CancelGameMouse();
        friend struct ScrollView;
        bool IsUIScrollViewHoverAllowed(Node const* node_);
        bool QueryUIHover(Node const* node_, bool reuse) const;
        // Reuse only between unmodified, built-in ScrollView updates. Public Node
        // fields can be written directly by user code, so arbitrary callbacks and
        // queries outside UpdateUI must always observe the live tree.
        bool uiHoverCacheEnabled{};
        mutable bool uiHoverCacheValid{};
        mutable XY uiHoverCachePosition{};
        mutable Weak<Node> uiHoverCacheTop;
    };

}
