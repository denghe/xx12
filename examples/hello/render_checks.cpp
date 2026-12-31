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

    void CheckQuadShaders() {
        FrameBuffer fb;
        fb.Init();

        RGBA8 pixelsA[16]{};
        RGBA8 pixelsB[16]{};
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                pixelsA[y * 4 + x] = { uint8_t(40 + x * 60), uint8_t(50 + y * 55), uint8_t(100 + ((x + y) & 1) * 120), uint8_t(180 + ((x ^ y) & 1) * 75) };
                pixelsB[y * 4 + x] = { uint8_t(220 - y * 45), uint8_t(60 + x * 50), uint8_t(40 + (x + y) * 25), 255 };
            }
        }
        auto texA = xx::LoadTexture(pixelsA, 4, 4, TextureFormat::RGBA8);
        auto texB = xx::LoadTexture(pixelsB, 4, 4, TextureFormat::RGBA8);
        texA.SetParm(TextureFilter::Nearest, TextureWrap::Clamp);
        texB.SetParm(TextureFilter::Linear, TextureWrap::Clamp);

        Frame frameA(MakeShared<Texture>(std::move(texA)));
        frameA.anchor = { 0.25f, 0.75f };
        Frame frameB(MakeShared<Texture>(std::move(texB)));

        auto drawBatch = [&](auto& q) {
            // Center anchor, default extra
            q.Draw(frameA.tex.pointer, { 0, 0, 4, 4 }, { 32, 32 }, 0.5f, { 10, 10 }, 0.f, 1.f, RGBA8_White, {});
            // TopLeft anchor, rotated, tinted
            q.Draw(frameB.tex.pointer, { 1, 0, 3, 4 }, { 70, 14 }, 0.f, { 9, 7 }, 0.45f, 1.f, { 210, 180, 240, 220 }, {});
            // Custom anchor, colorMult > 1 and addColor
            q.Draw(frameA.tex.pointer, { 0, 1, 4, 3 }, { 130, 60 }, { 0.2f, 0.8f }, { 12, 10 }, -0.7f, 1.4f, { 180, 160, 140, 255 }, { 30, 50, 20, 0 });
            // colorMult < 1 + alpha blend over previous quad
            q.Draw(frameB.tex.pointer, { 0, 0, 4, 4 }, { 142, 66 }, 0.5f, { 11, 11 }, 0.25f, 0.65f, { 255, 220, 190, 170 }, { 12, 24, 36, 0 });
            // DrawFrame (uses custom anchor on frameA)
            q.DrawFrame(frameA, { 205, 72 }, { 10, 12 }, 0.9f, 1.15f, { 240, 250, 255, 255 }, { 15, 0, 25, 0 });
        };

        std::vector<RGBA8> imgUber(256 * 128), imgSimple(256 * 128);
        auto dstUber = fb.Draw({ 256, 128 }, true, RGBA8{ 12, 18, 28, 255 }, [&] { drawBatch(Quad()); });
        dstUber->texture.Read(imgUber.data(), 256 * 4, 0, 0, 256, 128);

        auto dstSimple = fb.Draw({ 256, 128 }, true, RGBA8{ 12, 18, 28, 255 }, [&] { drawBatch(QuadSimple()); });
        dstSimple->texture.Read(imgSimple.data(), 256 * 4, 0, 0, 256, 128);

        int maxDiff = 0;
        for (size_t i = 0; i < imgUber.size(); ++i) {
            maxDiff = std::max(maxDiff, std::abs(int(imgUber[i].r) - int(imgSimple[i].r)));
            maxDiff = std::max(maxDiff, std::abs(int(imgUber[i].g) - int(imgSimple[i].g)));
            maxDiff = std::max(maxDiff, std::abs(int(imgUber[i].b) - int(imgSimple[i].b)));
            maxDiff = std::max(maxDiff, std::abs(int(imgUber[i].a) - int(imgSimple[i].a)));
        }
        CHECK(maxDiff == 0);

        // Quad Uber modes with colorMult premultiplied in VS (Gray, Ring, Glow)
        auto dstModes = fb.Draw({ 128, 64 }, true, RGBA8{}, [&] {
            auto& q = Quad();
            // Gray with colorMult = 0.5 on white pixel -> (128, 128, 128, 255)
            q.DrawGray(whiteTex.tex.pointer, whiteTex.uvRect, { 16, 16 }, 0.5f, { 16, 16 }, 0.f, 0.5f, RGBA8_White);
            // Ring solid disc with colorMult = 0.5 on red -> ~(128, 0, 0, 255)
            q.DrawRing({ 56, 32 }, 16.f, 0.f, RGBA8_Red, 0.f, 0.f, 0.5f, 0.f, 0.5f);
            // Glow with colorMult = 0.5, intensity = 0.5 on green -> ~(0, 64, 0, 255)
            q.DrawGlow({ 100, 32 }, 16.f, RGBA8_Green, 1.f, 0.5f, 0.5f, 0.5f);
        });
        RGBA8 pGray{}, pRing{}, pGlow{};
        dstModes->texture.Read(&pGray, 4, 16, 16, 1, 1);
        dstModes->texture.Read(&pRing, 4, 56, 32, 1, 1);
        dstModes->texture.Read(&pGlow, 4, 100, 32, 1, 1);
        CHECK(std::abs(int(pGray.r) - 128) <= 1 && pGray.r == pGray.g && pGray.g == pGray.b && pGray.a == 255);
        CHECK(std::abs(int(pRing.r) - 128) <= 1 && pRing.g == 0 && pRing.b == 0 && pRing.a == 255);
        CHECK(pGlow.r == 0 && std::abs(int(pGlow.g) - 64) <= 1 && pGlow.b == 0 && pGlow.a == 255);

        // Quad::DrawTilingOffset
        RGBA8 checker[4]{ RGBA8_Red, RGBA8_Green, RGBA8_Blue, RGBA8_White };
        auto tileTex = xx::LoadTexture(checker, 2, 2, TextureFormat::RGBA8);
        tileTex.SetParm(TextureFilter::Nearest, TextureWrap::Repeat);
        auto dstTile = fb.Draw({ 64, 64 }, true, RGBA8{}, [&] {
            Quad().DrawTilingOffset(&tileTex, tileTex.Rect(), {}, 0.f, { 32, 32 }, { 2.f, 2.f }, { 0.5f, 0.f }, 0.f, 1.f, RGBA8_White);
        });
        RGBA8 p0{}, p1{}, p2{};
        dstTile->texture.Read(&p0, 4, 4, 4, 1, 1);    // shifted by +0.5 in U -> green
        dstTile->texture.Read(&p1, 4, 20, 4, 1, 1);   // next half-tile -> red
        dstTile->texture.Read(&p2, 4, 4, 20, 1, 1);   // second row, shifted -> white
        CHECK(p0.r == 0 && p0.g == 255 && p0.b == 0);
        CHECK(p1.r == 255 && p1.g == 0 && p1.b == 0);
        CHECK(p2.r == 255 && p2.g == 255 && p2.b == 255);

        // Standalone QuadGoldenRays
        auto dstRays = fb.Draw({ 128, 128 }, true, RGBA8{}, [&] {
            auto& rays = QuadGoldenRays();
            rays.Draw({ 64, 64 }, 1.25f, 0.f, { 255, 255, 250, 255 }, { 255, 224, 112, 255 }); // zero radius no-op
            rays.Draw({ 64, 64 }, 1.25f, 48.f, { 255, 255, 250, 255 }, { 255, 224, 112, 255 },
                12.f, 2.f, 1.1f, 0.5f, 0.1f, 2.0f, 1.0f, 1.0f);
        });
        RGBA8 rayCenter{}, rayCorner{};
        dstRays->texture.Read(&rayCenter, 4, 64, 64, 1, 1);
        dstRays->texture.Read(&rayCorner, 4, 2, 2, 1, 1);
        CHECK(rayCenter.r > 120 && rayCenter.g > 110 && rayCenter.a > 120);
        CHECK(rayCorner.r == 0 && rayCorner.g == 0 && rayCorner.b == 0 && rayCorner.a == 0);
    }

    void CheckCRT() {
        FrameBuffer fb;
        fb.Init();
        // White 1x1 source isolates the Shader_CRT scanline modulation:
        //   G *= sin(uv.y * u_resolution.y) * 0.2 + 1
        //   R,B *= cos(uv.y * u_resolution.y) * 0.2 + 1
        // uv spans 0..1 top-to-bottom, so the pattern depends only on the row.
        constexpr int W = 512, H = 256;
        auto dst = fb.Draw({ W, H }, true, RGBA8{}, [&] {
            CRT().Draw(whiteTex.tex.pointer);
        });
        std::vector<RGBA8> img(W * H);
        dst->texture.Read(img.data(), W * 4, 0, 0, W, H);
        int maxErr = 0, maxModulation = 0;
        for (int y = 0; y < H; ++y) {
            float row = ((float(y) + 0.5f) / float(H) * 2.f - 1.f) * float(H);
            int expG = int(std::clamp((std::sin(row) * 0.2f + 1.f) * 255.f + 0.5f, 0.f, 255.f));
            int expRB = int(std::clamp((std::cos(row) * 0.2f + 1.f) * 255.f + 0.5f, 0.f, 255.f));
            maxModulation = std::max({ maxModulation, std::abs(expG - 255), std::abs(expRB - 255) });
            for (int x : { 0, 1, 77, W - 1 }) {
                auto p = img[y * W + x];
                maxErr = std::max({ maxErr, std::abs(int(p.g) - expG), std::abs(int(p.r) - expRB),
                    std::abs(int(p.b) - expRB), std::abs(int(p.a) - 255) });
            }
        }
        CHECK(maxModulation > 25);
        CHECK(maxErr <= 2);
    }

    void CheckCRTPipeline() {
        FrameBuffer fb;
        fb.Init();
        // FillGap pass: zero gap is identity; +/-0.25 clamps UVs to [0, 0.5] / [0.5, 1]
        // (u_resolution = 4x1, pixel = 0.25, so the clamped edge lands at 0.5).
        RGBA8 row[4]{ { 10, 0, 0, 255 }, { 20, 0, 0, 255 }, { 30, 0, 0, 255 }, { 40, 0, 0, 255 } };
        auto rowTex = xx::LoadTexture(row, 4, 1, TextureFormat::RGBA8);
        RGBA8 out[4]{};
        auto dst = fb.Draw({ 4, 1 }, true, RGBA8{}, [&] { FillGap().Draw(&rowTex, { 4.f, 1.f }); });
        dst->texture.Read(out, 16, 0, 0, 4, 1);
        CHECK(out[0].r == 10 && out[1].r == 20 && out[2].r == 30 && out[3].r == 40);
        dst = fb.Draw({ 4, 1 }, true, RGBA8{}, [&] { FillGap().Draw(&rowTex, { 4.f, 1.f }, { 0.25f, 0.f }); });
        dst->texture.Read(out, 16, 0, 0, 4, 1);
        CHECK(out[0].r == 10 && out[1].r == 20 && out[2].r == 30 && out[3].r == 30);
        dst = fb.Draw({ 4, 1 }, true, RGBA8{}, [&] { FillGap().Draw(&rowTex, { 4.f, 1.f }, { -0.25f, 0.f }); });
        dst->texture.Read(out, 16, 0, 0, 4, 1);
        CHECK(out[0].r == 30 && out[1].r == 30 && out[2].r == 30 && out[3].r == 40);

        // ShockWave pass: idle parameters copy the surface; an active ring displaces samples
        // radially near the wavefront while leaving the centre untouched.
        std::vector<RGBA8> pattern(16 * 16);
        for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x)
            pattern[y * 16 + x] = { uint8_t(x * 16), uint8_t(y * 16), 0, 255 };
        auto patternTex = xx::LoadTexture(pattern.data(), 16, 16, TextureFormat::RGBA8);
        std::vector<RGBA8> img(16 * 16), img2(16 * 16);
        dst = fb.Draw({ 16, 16 }, true, RGBA8{}, [&] { ShockWave().Draw(&patternTex, { 16.f, 16.f }, { 0.5f, 0.5f }, 0.f, 0.f, 0.f); });
        dst->texture.Read(img.data(), 64, 0, 0, 16, 16);
        CHECK(!memcmp(img.data(), pattern.data(), 16 * 16 * sizeof(RGBA8)));
        dst = fb.Draw({ 16, 16 }, true, RGBA8{}, [&] { ShockWave().Draw(&patternTex, { 16.f, 16.f }, { 0.5f, 0.5f }, 0.05f, 0.5f, 0.2f); });
        dst->texture.Read(img2.data(), 64, 0, 0, 16, 16);
        CHECK(img2[8 * 16 + 8].r == pattern[8 * 16 + 8].r && img2[8 * 16 + 8].g == pattern[8 * 16 + 8].g);
        CHECK(img2[8 * 16 + 12].r < pattern[8 * 16 + 12].r);
    }

    void GfxInit() override {
        CheckOutputShortcuts();
        CheckMips();
        CheckTiledEx();
        CheckTargets();
        CheckQuadShaders();
        CheckCRT();
        CheckCRTPipeline();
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
