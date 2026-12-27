#include "pch.h"
#include "xx_framebuffer.h"

namespace {
using namespace xx;

// Keep these checks enabled in Release builds.
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "line %d failed: %s\n", __LINE__, #expr); ++failures; } } while (false)

struct RenderChecks : GameBase {
    int failures{};

    void Init() override {
        hiddenWindow = true;
        windowSize = designSize = { 512, 256 };
        sysFontChars = U" ABC";
    }

    void CheckMips() {
        uint8_t row[]{ 0, 0, 0, 0, 255 }, result[5]{};
        auto a = xx::LoadTexture(row, 5, 1, TextureFormat::R8, 2);
        CHECK(a.texture.GetDesc().MipLevels == 2);
        a.texture.Read(result, 2, 0, 0, 2, 1, 1);
        CHECK(result[0] == 0 && result[1] == 102);
        a.TryGenerateMipmap();
        CHECK(a.texture.GetDesc().MipLevels == 3);
        a.texture.Read(result, 5, 0, 0, 5, 1);
        CHECK(!memcmp(result, row, 5));
        a.texture.Read(result, 1, 0, 0, 1, 1, 2);
        CHECK(result[0] == 51);
        memset(row, 73, sizeof(row));
        a.texture.Upload(row, 5);
        a.TryGenerateMipmap();
        a.texture.Read(result, 1, 0, 0, 1, 1, 2);
        CHECK(result[0] == 73);
        uint8_t col[]{ 0, 0, 255 };
        auto b = xx::LoadTexture(col, 1, 3, TextureFormat::R8, 99);
        CHECK(b.texture.GetDesc().MipLevels == 2);
        b.texture.Read(result, 1, 0, 0, 1, 1, 1);
        CHECK(result[0] == 85);
        auto c = xx::LoadTexture(col, 1, 1, TextureFormat::RGB8);
        c.TryGenerateMipmap();
        CHECK(c.texture.GetDesc().MipLevels == 1);
        uint8_t pixels[16]{ 20, 40, 60, 80 };
        auto rgba = xx::LoadTexture(pixels, 2, 2, TextureFormat::RGBA8, 2);
        rgba.texture.Read(result, 4, 0, 0, 1, 1, 1);
        CHECK(result[0] == 5 && result[1] == 10 && result[2] == 15 && result[3] == 20);

        // A point-sampled checkerboard turns gray only if the quad shader
        // actually sees the new mip chain after the first draw.
        uint8_t checker[8 * 8 * 3];
        for (int i = 0; i < 64; ++i) memset(checker + i * 3, ((i / 8 + i) & 1) * 255, 3);
        auto rgb = xx::LoadTexture(checker, 8, 8, TextureFormat::RGB8);
        FrameBuffer fb;
        fb.Init();
        auto dst = fb.Draw({ 16, 8 }, true, RGBA8{}, [&] {
            Quad().Draw(rgb, rgb, {}, 0, 0.5f);
            rgb.TryGenerateMipmap();
            Quad().Draw(rgb, rgb, { 8, 0 }, 0, 0.5f);
        });
        dst->texture.Read(result, 4, 2, 2, 1, 1);
        CHECK(result[0] == 0 || result[0] == 255);
        dst->texture.Read(result, 4, 10, 2, 1, 1);
        CHECK((result[0] == 127 || result[0] == 128) && result[3] == 255);
    }

    void CheckTiledEx() {
        // Non-square tiles, both sides of a row boundary, and the highest uint16 index.
        std::vector<RGBA8> pixels(512 * 256);
        uint16_t ids[]{ 0, 255, 256, 65535 };
        for (int n = 0; n < 4; ++n) {
            pixels[ids[n] * 2] = { uint8_t(10 + n), 0, 0, 255 };
            pixels[ids[n] * 2 + 1] = { 0, uint8_t(20 + n), 0, 255 };
        }
        auto atlas = xx::LoadTexture(pixels.data(), 512, 256, TextureFormat::RGBA8);
        auto map = LoadTiledTextureEx(ids, 2, 2);
        FrameBuffer fb;
        fb.Init();
        auto dst = fb.Draw({ 4, 2 }, true, RGBA8{}, [&] {
            TiledEx().Alloc(&atlas, &map)->Fill({ 2, 1 }, 1, { 2, 1 });
        });
        RGBA8 result[8]{};
        dst->texture.Read(result, 16, 0, 0, 4, 2);
        for (int n = 0; n < 4; ++n) {
            CHECK(result[n * 2] == pixels[ids[n] * 2]);
            CHECK(result[n * 2 + 1] == pixels[ids[n] * 2 + 1]);
        }

        // Switch pipelines in one pass. Legacy maps still carry an 8-bit multiplier.
        std::array<uint8_t, 2> oldIds[]{ {255, 255}, {0, 0} };
        auto oldMap = LoadTiledTexture(oldIds, 2, 1, { 2, 1 });
        auto row = xx::LoadTexture(pixels.data(), 512, 1, TextureFormat::RGBA8);
        dst = fb.Draw({ 4, 3 }, true, RGBA8{}, [&] {
            Tiled().Alloc(&row, &oldMap)->Fill({ 2, .5f }, 1, { 2, 1 });
            TiledEx().Alloc(&row, &map)->Fill({ 2, 2 }, 1, { 2, 1 });
        });
        RGBA8 mixed[12]{};
        dst->texture.Read(mixed, 16, 0, 0, 4, 3);
        CHECK(mixed[0] == pixels[510] && mixed[1] == pixels[511]);
        CHECK(mixed[2] == RGBA8_Zero && mixed[3] == RGBA8_Zero);
        CHECK(mixed[4] == pixels[0] && mixed[6] == pixels[510]);
        for (int n = 8; n < 12; ++n) CHECK(mixed[n] == RGBA8_Zero); // outside this atlas

        // BC6H UF16 mode 11, selector zero. Check block-row pitch, mip selection,
        // and a red highlight above paper white in a floating-point target.
        Texture bc;
        bc.size = {8,8};
        bc.texture.Init(8, 8, DXGI_FORMAT_BC6H_UF16, false, 1, {}, 2);
        bc.SetParm(TextureFilter::Linear);
        std::array<uint64_t, 8> blocks{3,0, 3,0, 3 | (495ull << 15),0, 3,0};
        std::array<uint64_t, 2> highlight{3 | (529ull << 5),0};
        bc.texture.Upload(blocks.data(), 32);
        bc.texture.Upload(highlight.data(), 16, 1);
        std::array<uint64_t, 8> copy{};
        bc.texture.Read(copy.data(), 32, 0, 0, 8, 8);
        CHECK(copy == blocks);
        auto hdr = MakeShared<Texture>();
        hdr->size = {4,4};
        hdr->texture.Init(4, 4, DXGI_FORMAT_R16G16B16A16_FLOAT, true);
        auto single = LoadTiledTextureEx(ids, 1, 1);
        fb.DrawTo(hdr, RGBA8{}, [&] {
            auto item = TiledEx().Alloc(&bc, &single);
            item->Fill({4,4}, .5f, 8);
            item->mipLevel = 1;
        });
        uint16_t half[4]{};
        hdr->texture.Read(half, 8, 2, 2, 1, 1);
        CHECK(half[0] == 529 * 31 + 15 && half[1] == 0 && half[2] == 0 && half[3] == 0x3c00);
    }

    void CheckTargets() {
        FrameBuffer fb, output;
        fb.Init();
        output.Init();
        auto paint = [&](RGBA8 tint) {
            Quad().Draw(whiteTex, whiteTex, {}, 0, windowSize / whiteTex.Size(), 0, 1, tint);
        };
        auto tex = fb.Draw({ 7, 5 }, true, RGBA8{}, [&] { paint({ 11, 22, 33, 255 }); });
        auto dst = output.Draw({ 32, 32 }, true, RGBA8{}, [&] {
            DX12SetScissorRect(0, 0, 24, 24);
            DX12SetScissorEnabled(true);
            Quad().Draw(tex, tex->Rect(), {}, 0);
            tex->TryGenerateMipmap();
            CHECK(fb.fb.view.GetDesc().MipLevels == 3);
            CHECK(!tex->bindlessPage);
            Quad().Draw(tex, tex->Rect(), { 20, 20 }, 0);
        });
        uint8_t pixel[4]{};
        for (UINT p : { 2u, 22u }) {
            dst->texture.Read(pixel, 4, p, p, 1, 1);
            CHECK(pixel[0] == 11 && pixel[1] == 22 && pixel[2] == 33 && pixel[3] == 255);
        }
        dst->texture.Read(pixel, 4, 25, 22, 1, 1);
        CHECK(pixel[0] == 0);
        fb.DrawTo(tex, RGBA8{}, [&] {
            paint({ 42, 53, 64, 255 });
            tex->TryGenerateMipmap(2);
            CHECK(tex->texture.GetDesc().MipLevels == 3);
        });
        tex->TryGenerateMipmap();
        fb.fb.view.Read(pixel, 4, 0, 0, 1, 1, 2);
        CHECK(pixel[0] == 42 && pixel[1] == 53 && pixel[2] == 64 && pixel[3] == 255);
    }

    int CountQuads(Node& node) {
        auto before = drawVerts;
        node.Draw();
        ShaderEnd();
        return (drawVerts - before) / 6;
    }

    void CheckUI() {
        auto root = MakeShared<Node>();
        root->InitRoot(1);
        auto view = root->Make<ScrollView>();
        view->Init(0, {}, {}, 1, 64, { 64, 128 }, {});
        auto red = view->MakeContent<Image>();
        auto green = view->MakeContent<Image>();
        red->Init(2, {}, {}, whiteTex, 32, false, ImageRadians::Zero, RGBA8_Red);
        green->Init(1, {}, {}, whiteTex, 32, false, ImageRadians::Zero, RGBA8_Green);
        FrameBuffer fb;
        fb.Init();
        auto sample = [&] {
            auto dst = fb.Draw({ 64, 64 }, true, RGBA8{}, [&] { view->Draw(); });
            RGBA8 pixel{};
            dst->texture.Read(&pixel, 4, 10, 10, 1, 1);
            return pixel;
        };
        UpdateUILayout();
        CHECK(sample().r == 255);
        CHECK(sample().r == 255);
        green->z = 3;
        green->InvalidateViewDrawList();
        UpdateUILayout();
        CHECK(sample().g == 255);
        red->z = 4;
        red->FillTrans();
        UpdateUILayout();
        CHECK(sample().r == 255);
        red->SetVisibleRecursive(false);
        UpdateUILayout();
        CHECK(sample().g == 255);
        green->position.y = 64;
        green->FillTrans();
        UpdateUILayout(); // No render between updates.
        view->UpdateContentPosition({ 0, -64 });
        UpdateUILayout();
        CHECK(sample().g == 255);
        green->SetFrame({});
        CHECK(sample().g == 0);
        green->SetFrame(whiteTex);
        CHECK(sample().g == 255);
        green->SwapRemove();
        UpdateUILayout();
        CHECK(sample().g == 0);
        view->InitContentSize({ 64, 160 }, false);
        CHECK(view->children[0]->worldSize.y == 160);

        auto input = root->Make<TextInput>();
        input->Init(1, {}, {}, { 180, 42 }, 24).SetText("ABC").SelectAll();
        input->SetFocus();
        auto n = CountQuads(*input);
        CHECK(n >= 5 && CountQuads(*input) == n);
        time += 0.6f;
        input->Update();
        CHECK(CountQuads(*input) == n - 1);
        input->LostFocus();
        CHECK(CountQuads(*input) == n - 2);
        auto log = root->Make<LogView>();
        log->Init(0, {}, {}, 1, 64, 4, {}).Image(whiteTex, 16);
        UpdateUILayout();
        CHECK(CountQuads(*log) == 1);
        log->ClearLogs();
        UpdateUILayout();
        CHECK(CountQuads(*log) == 0);
        view->SwapRemove();
        log->Append(view);
        UpdateUILayout();
        CHECK(view->scissor.TryGetPointer() == log.pointer);
        CHECK(red->scissor.TryGetPointer() == view.pointer);
        view->UpdateContentPosition({});
        red->SetVisibleRecursive(true);
        UpdateUILayout();
        CHECK(CountQuads(*log) == 1);
    }

    void CheckControls() {
        auto root = MakeShared<Node>();
        root->InitRoot(1);
        auto link = root->Make<Link>();
        LinkDefaults style;
        style.underlineThickness = 2;
        link->Init(1, {}, {}, 20, "ABC", style);
        CHECK(CountQuads(*link) == 1);
        link->SetTextFTR("");
        CHECK(CountQuads(*link) == 0);

        auto menu = root->Make<DropDownList>();
        menu->InitBegin(1, {}, {}, { 120, 30 });
        menu->itemDefaults.hoverBackgroundBrightness = 0.5f;
        menu->items.Emplace(U"A");
        menu->items.Emplace(U"B");
        menu->InitEnd();
        menu->PopList();
        UpdateUILayout();
        CHECK(menu->IsOpen());
        if (menu->IsOpen()) {
            auto item = menu->ItemsAt(0);
            CHECK(CountQuads(*item) == 0);
            item->SetHighLight(true);
            CHECK(CountQuads(*item) == 1);
            item->SetHighLight(false);
            CHECK(CountQuads(*item) == 0);
            menu->CloseList();
        }

        auto bar = root->Make<TaskBar>();
        bar->Init();
        auto a = root->Make<Window>();
        auto b = root->Make<Window>();
        a->Init(10, {}, {}, { 220, 140 }, "A").SetTaskBar(bar);
        b->Init(20, {}, {}, { 220, 140 }, "B").SetTaskBar(bar);
        bar->Update();
        UpdateUILayout();
        CHECK(CountQuads(*bar) == 2);
        auto task = bar->FindButton(a.pointer);
        CHECK(task);
        if (task) {
            auto inactive = CountQuads(*task);
            a->BringToFront();
            UpdateUILayout();
            CHECK(CountQuads(*task) > inactive);
        }
        auto normal = CountQuads(*a);
        a->SetModal();
        UpdateUILayout();
        CHECK(CountQuads(*a) == normal + 1);
        a->SetModal(false);
        CHECK(CountQuads(*a) == normal);
    }

    void CheckOutputShortcuts() {
        auto initial = DXGetOutputInfo();
        CHECK(initial.requested == DXOutputMode::Auto && !initial.vsync && initial.maxFrameRate == 0.f);
        CHECK(defaultVSyncKey == GLFW_KEY_F7 && defaultFrameLimitKey == GLFW_KEY_F10);
        CHECK(defaultHDRKey == GLFW_KEY_F11);
        auto press = [&](int key) {
            HandleKey(key, GLFW_PRESS, 0);
            CHECK(!keyboard[key]);
            HandleKey(key, GLFW_REPEAT, 0);
            HandleKey(key, GLFW_RELEASE, 0);
        };
        CHECK(!showFPS && defaultFPSKey == GLFW_KEY_F9);
        press(GLFW_KEY_F9);
        CHECK(showFPS && !captureRequested);
        press(GLFW_KEY_F9);
        CHECK(!showFPS);
        defaultFPSKey = 0;
        HandleKey(GLFW_KEY_F9, GLFW_PRESS, 0);
        CHECK(keyboard[GLFW_KEY_F9] && !showFPS);
        HandleKey(GLFW_KEY_F9, GLFW_RELEASE, 0);
        defaultFPSKey = GLFW_KEY_F6;
        press(GLFW_KEY_F6);
        CHECK(showFPS);
        press(GLFW_KEY_F6);
        CHECK(!showFPS);
        defaultFPSKey = GLFW_KEY_F9;
        HandleKey(GLFW_KEY_F12, GLFW_PRESS, 0);
        CHECK(keyboard[GLFW_KEY_F12] && !captureRequested);
        HandleKey(GLFW_KEY_F12, GLFW_RELEASE, 0);
        CHECK(defaultCaptureKey == GLFW_KEY_F8);
        press(GLFW_KEY_F8);
        CHECK(captureRequested && !showFPS);
        captureRequested = false;

        auto checkPacing = [&](bool vsync, float limit) {
            auto info = DXGetOutputInfo();
            CHECK(info.vsync == vsync && outputConfig.vsync == vsync);
            CHECK(info.maxFrameRate == limit && outputConfig.maxFrameRate == limit);
            CHECK(info.requested == initial.requested && !captureRequested && !showFPS);
        };
        checkPacing(false, 0.f);
        press(GLFW_KEY_F7);
        checkPacing(true, 0.f);
        press(GLFW_KEY_F10);
        checkPacing(true, 120.f);
        press(GLFW_KEY_F7);
        checkPacing(false, 120.f);
        press(GLFW_KEY_F10);
        checkPacing(false, 0.f);

        defaultFrameLimitKey = 0;
        HandleKey(GLFW_KEY_F10, GLFW_PRESS, 0);
        CHECK(keyboard[GLFW_KEY_F10]);
        HandleKey(GLFW_KEY_F10, GLFW_RELEASE, 0);
        checkPacing(false, 0.f);
        defaultFrameLimitKey = GLFW_KEY_F6;
        DXSetMaxFrameRate(60.f);
        press(GLFW_KEY_F6);
        checkPacing(false, 0.f);
        defaultFrameLimitKey = GLFW_KEY_F10;
        press(GLFW_KEY_F10);
        checkPacing(false, 60.f);
        for (bool hdr : { !initial.hdrActive, initial.hdrActive }) {
            press(GLFW_KEY_F11);
            DXRefreshOutput();
            auto info = DXGetOutputInfo();
            CHECK(info.requested == (hdr ? DXOutputMode::HDR : DXOutputMode::SDR));
            CHECK(info.hdrActive == (hdr && info.hdrAvailable));
            CHECK(info.vsync == initial.vsync && info.maxFrameRate == 60.f && !captureRequested);
        }
        press(GLFW_KEY_F10);
        CHECK(DXGetOutputInfo().maxFrameRate == 0.f);
    }

    void GfxInit() override {
        CheckOutputShortcuts();
        CheckMips();
        CheckTiledEx();
        CheckTargets();
        CheckUI();
        CheckControls();
        fprintf(stderr, "Render checks finished with %d failures\n", failures);
        running = false;
    }
};
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    xx::LogInit();
    auto logShutdown = xx::MakeScopeGuard(xx::LogShutdown);
    RenderChecks game;
    auto result = game.Run();
    return result ? result : game.failures;
}
