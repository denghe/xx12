#include "xx_bmfont.h"
#include "xx_file.h"
#include "xx_gamebase.h"
#include <unordered_set>

#ifdef _WIN32
#include <windows.h>
#include <dwrite.h>
#include <TaskScheduler.h>
#endif

namespace xx {
	
    void BMFont::Clear(bool clearTexs_) {
        memset(charArray.data(), 0, sizeof(charArray));
        charMap.clear();
        kernings.clear();
        if (clearTexs_) {
            texs.Clear();
        }
        texFNs.Clear();
        paddingLeft = paddingTop = paddingRight = paddingBottom = 0;
        fontSize = 0;
        lineHeight = 0;
        fullPath.clear();
    }

    // Load a binary .fnt file and its PNG textures.
    // return 0: success
    int32_t BMFont::Init(std::string_view fn_, bool autoLoadTexture_) {
        auto p = GameBase::instance->GetFullPath(fn_);
        auto d = ReadAllBytes_sv(p);
        if (d.len < 4) return __LINE__; // throw std::logic_error(ToString("BMFont file's size is too small. fn = ", p));
        if (std::string_view((char*)d.buf, 3) != "BMF"sv) return __LINE__; // throw std::logic_error(ToString("bad BMFont format. fn = ", p));
        if (d[3] != 3) return __LINE__; // throw std::logic_error(ToString("BMFont only support version 3. fn = ", p));
        if (auto r = Init(d.buf, d.len, p, autoLoadTexture_); r) return r;
        return 0;
    }
        
    // Load font data from memory and optionally load its textures.
    // Set autoLoadTexture_ to false to use textures supplied in texs.
    int32_t BMFont::Init(uint8_t const* buf_, size_t len_, std::string fullPath_, bool autoLoadTexture_) {
        Data_r d{ buf_, len_ };

        // Reset the previous font data before loading.
        Clear(autoLoadTexture_);
        uint16_t pages{};

        (void)d.ReadJump(4);  // skip BMF\x3
        while (d.HasLeft()) {
            uint8_t blockId;
            if (auto r = d.ReadFixed(blockId)) return __LINE__; // throw std::logic_error(ToString("BMFont read blockId error. r = ", r, ". fn = ", p));
            uint32_t blockSize;
            if (auto r = d.ReadFixed(blockSize)) return __LINE__; // throw std::logic_error(ToString("BMFont read blockSize error. r = ", r, ". fn = ", p));
            if (d.offset + blockSize > d.len) return __LINE__; // throw std::logic_error(ToString("BMFont bad blockSize = ", blockSize, ". fn = ", p));

            Data_r dr(d.buf + d.offset, blockSize);
            if (blockId == 1) {
                /*
                    fontSize       2   int      0
                    bitField       1   bits     2  bit 0: smooth, bit 1: unicode, bit 2: italic, bit 3: bold, bit 4: fixedHeight, bits 5-7: reserved
                    charSet        1   uint     3
                    stretchH       2   uint     4
                    aa             1   uint     6
                    paddingUp      1   uint     7
                    paddingRight   1   uint     8
                    paddingDown    1   uint     9
                    paddingLeft    1   uint     10
                    spacingHoriz   1   uint     11
                    spacingVert    1   uint     12
                    outline        1   uint     13 added with version 2
                    fontName       n+1 string   14 null terminated string with length n
                    */

                if (auto r = dr.ReadFixed(fontSize)) return __LINE__; // throw std::logic_error(ToString("BMFont read fontSize error. r = ", r, ". fn = ", p));
                if (auto r = dr.ReadJump(5)) return __LINE__; // throw std::logic_error(ToString("BMFont read jump 5 error. r = ", r, ". fn = ", p));
                if (auto r = dr.ReadFixed(paddingTop)) return __LINE__; // throw std::logic_error(ToString("BMFont read paddingTop error. r = ", r, ". fn = ", p));
                if (auto r = dr.ReadFixed(paddingRight)) return __LINE__; // throw std::logic_error(ToString("BMFont read paddingRight error. r = ", r, ". fn = ", p));
                if (auto r = dr.ReadFixed(paddingBottom)) return __LINE__; // throw std::logic_error(ToString("BMFont read paddingBottom error. r = ", r, ". fn = ", p));
                if (auto r = dr.ReadFixed(paddingLeft)) return __LINE__; // throw std::logic_error(ToString("BMFont read paddingLeft error. r = ", r, ". fn = ", p));
                fontSize = std::abs(fontSize);  // The stored font size may be negative.

            }
            else if (blockId == 2) {
                /*
                    lineHeight 2   uint    0
                    base       2   uint    2
                    scaleW     2   uint    4
                    scaleH     2   uint    6
                    pages      2   uint    8
                    bitField   1   bits    10  bits 0-6: reserved, bit 7: packed
                    alphaChnl  1   uint    11
                    redChnl    1   uint    12
                    greenChnl  1   uint    13
                    blueChnl   1   uint    14
                    */

                if (auto r = dr.ReadFixed(lineHeight)) return __LINE__; // throw std::logic_error(ToString("BMFont read lineHeight error. r = ", r, ". fn = ", p));
                if (auto r = dr.ReadJump(6)) return __LINE__; // throw std::logic_error(ToString("BMFont read jump 6 error. r = ", r, ". fn = ", p));

                if (auto r = dr.ReadFixed(pages)) return __LINE__; // throw std::logic_error(ToString("BMFont read pages error. r = ", r, ". fn = ", p));
                if (pages < 1) return __LINE__; // throw std::logic_error(ToString("BMFont pages < 1. fn = ", p));

            }
            else if (blockId == 3) {
                /*
                    pageNames 	p*(n+1) 	strings 	0 	p null terminated strings, each with length n
                    */

                for (int i = 0; i < (int)pages; ++i) {
                    auto&& texFN = texFNs.Emplace();
                    if (auto r = dr.ReadCStr(texFN)) return __LINE__; // throw std::logic_error(ToString("BMFont read pageNames[", i, "] error. r = ", r, ". fn = ", p));
                }

                // Prepend the font file's directory to each texture filename.
                if (auto i = fullPath_.find_last_of("/"); i != fullPath_.npos) {
                    for (auto& s : texFNs) {
                        s = fullPath_.substr(0, i + 1) + s;
                    }
                }

            }
            else if (blockId == 4) {
                /*
                    id         4   uint    0+c*20  These fields are repeated until all characters have been described
                    x          2   uint    4+c*20
                    y          2   uint    6+c*20
                    width      2   uint    8+c*20
                    height     2   uint    10+c*20
                    xoffset    2   int     12+c*20
                    yoffset    2   int     14+c*20
                    xadvance   2   int     16+c*20
                    page       1   uint    18+c*20
                    chnl       1   uint    19+c*20
                    */

                for (uint32_t count = blockSize / 20, i = 0; i < count; i++) {
                    uint32_t id;
                    if (auto r = dr.ReadFixed(id)) return __LINE__; // throw std::logic_error(ToString("BMFont read id error. r = ", r, ". fn = ", p));

                    auto&& result = charMap.emplace(id, BMFontChar{});
                    if (!result.second) return __LINE__; // throw std::logic_error(ToString("BMFont insert to charRectMap error. BMFontChar id = ", id, ". fn = ", p));

                    auto& c = result.first->second;
                    if (auto r = dr.ReadFixed(c.x)) return __LINE__; // throw std::logic_error(ToString("BMFont read c.x error. r = ", r, ". fn = ", p));
                    if (auto r = dr.ReadFixed(c.y)) return __LINE__; // throw std::logic_error(ToString("BMFont read c.y error. r = ", r, ". fn = ", p));
                    if (auto r = dr.ReadFixed(c.width)) return __LINE__; // throw std::logic_error(ToString("BMFont read c.width error. r = ", r, ". fn = ", p));
                    if (auto r = dr.ReadFixed(c.height)) return __LINE__; // throw std::logic_error(ToString("BMFont read c.height error. r = ", r, ". fn = ", p));
                    if (auto r = dr.ReadFixed(c.xoffset)) return __LINE__; // throw std::logic_error(ToString("BMFont read c.xoffset error. r = ", r, ". fn = ", p));
                    if (auto r = dr.ReadFixed(c.yoffset)) return __LINE__; // throw std::logic_error(ToString("BMFont read c.yoffset error. r = ", r, ". fn = ", p));
                    if (auto r = dr.ReadFixed(c.xadvance)) return __LINE__; // throw std::logic_error(ToString("BMFont read c.xadvance error. r = ", r, ". fn = ", p));
                    if (auto r = dr.ReadFixed(c.page)) return __LINE__; // throw std::logic_error(ToString("BMFont read c.page error. r = ", r, ". fn = ", p));
                    if (c.page >= pages) return __LINE__; // throw std::logic_error(ToString("BMFont c.page out of range. c.page = ", c.page, ", pages = ", pages, ". fn = ", p));
                    if (auto r = dr.ReadFixed(c.chnl)) return __LINE__; // throw std::logic_error(ToString("BMFont read c.chnl error. r = ", r, ". fn = ", p));

                    if (id < 256) {
                        charArray[id] = c;
                    }
                }
            }
            else if (blockId == 5) {
                /*
                    first  4   uint    0+c*10 	These fields are repeated until all kerning pairs have been described
                    second 4   uint    4+c*10
                    amount 2   int     8+c*10
                    */

                uint32_t first, second;
                int16_t amount;
                for (uint32_t count = blockSize / 10, i = 0; i < count; i++) {
                    if (auto r = dr.ReadFixed(first)) return __LINE__; // throw std::logic_error(ToString("BMFont read first error. r = ", r, ". fn = ", p));
                    if (auto r = dr.ReadFixed(second)) return __LINE__; // throw std::logic_error(ToString("BMFont read second error. r = ", r, ". fn = ", p));
                    if (auto r = dr.ReadFixed(amount)) return __LINE__; // throw std::logic_error(ToString("BMFont read amount error. r = ", r, ". fn = ", p));

                    uint64_t key = ((uint64_t)first << 32) | ((uint64_t)second & 0xffffffffll);
                    kernings[key] = amount;
                }
            }

            if (auto r = d.ReadJump(blockSize)) return __LINE__; // throw std::logic_error(ToString("BMFont read jump blockSize error. blockSize = ", blockSize, ". r = ", r, ". fn = ", p));
        }

        // load textures
        if (autoLoadTexture_) {
            for (auto&& f : texFNs) {
                texs.Emplace(GameBase::instance->LoadTexture(f));
            }
        }

        if (texs.len) {
            // fill texId
            for (auto& c : charArray) {
                c.texId = texs[c.page].pointer;
            }
            for (auto& [k, v] : charMap) {
                v.texId = texs[v.page].pointer;
            }
        }

        // Store the full path for display after successful initialization.
        fullPath = std::move(fullPath_);
        return 0;
    }


    // Initialize the font and its textures from frames.
    void BMFont::Init(Frame const* frames_, int32_t frameCount_, int32_t const* charCodes_) {
        Clear();

		for (int32_t i = 0; i < frameCount_; ++i) {
			auto& c = charMap[charCodes_[i]];
			auto& f = frames_[i];
			c.x = f.uvRect.x;
			c.y = f.uvRect.y;
			c.width = f.uvRect.w;
			c.height = f.uvRect.h;
			c.xoffset = 0;
			c.yoffset = 0;
			c.xadvance = f.uvRect.w;
			c.chnl = 0;
			c.texId = f.tex.pointer;
			if (charCodes_[i] < 256) {
				charArray[charCodes_[i]] = c;
			}
			if (c.height > lineHeight) {
				lineHeight = c.height;
			}
            auto idx = texs.Find(f.tex);
            if (idx < 0) {
                idx = texs.len;
                texs.Emplace(f.tex);
            }
			c.page = idx;
		}
		fontSize = lineHeight;
    }

    // texture index: page
    BMFontChar const* BMFont::Get(char32_t charId) const {
        assert(charId >= 0);
        if (charId < 256) {
            auto& c = charArray[charId];
            if ((uint64_t&)c) {
                return &c;
            }
        }
        else {
            if (auto iter = charMap.find(charId); iter != charMap.end()) {
                return &iter->second;
            }
        }
        return nullptr;
    }

    float BMFont::GlyphWidth(char32_t charId, float fontSize_) const {
        if (auto* glyph = Get(charId)) {
            return glyph->xadvance * fontSize_ / fontSize;
        }
        return fontSize_;
    }

    float BMFont::TextWidth(std::u32string_view text, float fontSize_) const {
        float width{};
        for (auto c : text) width += GlyphWidth(c, fontSize_);
        return width;
    }

#ifdef _WIN32
    void BMFont::FillSystemFont(int32_t fontSize, std::u32string_view chars, wchar_t const* faceName) {
        Clear();
        this->fontSize = static_cast<int16_t>(fontSize);

        Microsoft::WRL::ComPtr<IDWriteFactory> factory;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(factory.GetAddressOf())))) {
            return;
        }

        Microsoft::WRL::ComPtr<IDWriteFontCollection> collection;
        if (FAILED(factory->GetSystemFontCollection(&collection))) return;

        UINT32 familyIndex = 0;
        BOOL exists = FALSE;
        if (faceName && faceName[0]) {
            collection->FindFamilyName(faceName, &familyIndex, &exists);
        }
        if (!exists) familyIndex = 0;

        Microsoft::WRL::ComPtr<IDWriteFontFamily> family;
        if (FAILED(collection->GetFontFamily(familyIndex, &family))) return;

        Microsoft::WRL::ComPtr<IDWriteFont> font;
        if (FAILED(family->GetFirstMatchingFont(
                DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,
                DWRITE_FONT_STYLE_NORMAL,
                &font))) {
            return;
        }

        Microsoft::WRL::ComPtr<IDWriteFontFace> fontFace;
        if (FAILED(font->CreateFontFace(&fontFace))) return;

        DWRITE_FONT_METRICS fontMetrics{};
        fontFace->GetMetrics(&fontMetrics);
        float const scale = static_cast<float>(fontSize) / static_cast<float>(fontMetrics.designUnitsPerEm);
        int32_t const ascentPx = static_cast<int32_t>(std::ceil(fontMetrics.ascent * scale));
        int32_t const descentPx = static_cast<int32_t>(std::ceil(fontMetrics.descent * scale));
        lineHeight = static_cast<uint16_t>(std::max(ascentPx + descentPx, fontSize));

        // Deduplicate BMP codepoints while preserving order.
        std::vector<char32_t> uniqueChars;
        std::unordered_set<char32_t> seen;
        uniqueChars.reserve(chars.size());
        for (char32_t ch : chars) {
            if (ch == U'\r' || ch == U'\n' || ch == U'\t' || ch == 0xFEFF || ch > 0xFFFF) continue;
            if (seen.insert(ch).second) uniqueChars.push_back(ch);
        }
        if (seen.insert(U' ').second) uniqueChars.push_back(U' ');

        struct GlyphResult {
            uint32_t threadIdx{};
            size_t offset{};
            int32_t w{};
            int32_t h{};
            int16_t xadvance{};
            int16_t xoffset{};
            int16_t yoffset{};
            bool valid{};
            bool empty{};
        };

        std::vector<GlyphResult> results(uniqueChars.size());

        enki::TaskScheduler scheduler;
        scheduler.Initialize();
        uint32_t const numThreads = scheduler.GetNumTaskThreads();
        std::vector<std::vector<uint8_t>> threadArenas(numThreads);
        std::vector<std::vector<uint8_t>> threadScratch(numThreads);
        size_t const estArenaBytes = (uniqueChars.size() / std::max(numThreads, 1u) + 1)
            * static_cast<size_t>(std::max(fontSize, 1)) * std::max(fontSize, 1);
        for (uint32_t t = 0; t < numThreads; ++t) {
            threadArenas[t].reserve(estArenaBytes);
            threadScratch[t].resize(static_cast<size_t>(std::max(fontSize, 1)) * std::max(fontSize, 1) * 6);
        }

        enki::TaskSet rasterTask(static_cast<uint32_t>(uniqueChars.size()),
            [&](enki::TaskSetPartition range, uint32_t threadIdx) {
                auto& arena = threadArenas[threadIdx];
                auto& grayBuf = threadScratch[threadIdx];
                float const zeroAdvance = 0.0f;
                DWRITE_GLYPH_OFFSET const zeroOffset{ 0.0f, 0.0f };

                for (uint32_t idx = range.start; idx < range.end; ++idx) {
                    char32_t ch = uniqueChars[idx];
                    UINT32 cp = static_cast<UINT32>(ch);
                    UINT16 glyphIndex = 0;
                    if (FAILED(fontFace->GetGlyphIndices(&cp, 1, &glyphIndex))) continue;
                    if (glyphIndex == 0 && ch != U' ') continue;

                    DWRITE_GLYPH_METRICS gm{};
                    if (FAILED(fontFace->GetDesignGlyphMetrics(&glyphIndex, 1, &gm, FALSE))) continue;

                    GlyphResult& res = results[idx];
                    res.xadvance = static_cast<int16_t>(std::lround(gm.advanceWidth * scale));

                    DWRITE_GLYPH_RUN run{};
                    run.fontFace = fontFace.Get();
                    run.fontEmSize = static_cast<float>(fontSize);
                    run.glyphCount = 1;
                    run.glyphIndices = &glyphIndex;
                    run.glyphAdvances = &zeroAdvance;
                    run.glyphOffsets = &zeroOffset;
                    run.isSideways = FALSE;
                    run.bidiLevel = 0;

                    Microsoft::WRL::ComPtr<IDWriteGlyphRunAnalysis> analysis;
                    HRESULT hr = factory->CreateGlyphRunAnalysis(
                        &run, 1.0f, nullptr,
                        DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC,
                        DWRITE_MEASURING_MODE_NATURAL,
                        0.0f, 0.0f, &analysis);
                    if (FAILED(hr) || !analysis) continue;

                    RECT bounds{};
                    if (FAILED(analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_CLEARTYPE_3x1, &bounds))) continue;

                    int32_t gw = bounds.right - bounds.left;
                    int32_t gh = bounds.bottom - bounds.top;
                    if (gw <= 0 || gh <= 0) {
                        res.valid = true;
                        res.empty = true;
                        continue;
                    }

                    size_t pixelCount = static_cast<size_t>(gw) * gh;
                    size_t needed = pixelCount * 3;
                    if (needed > grayBuf.size()) grayBuf.resize(needed);
                    if (FAILED(analysis->CreateAlphaTexture(
                            DWRITE_TEXTURE_CLEARTYPE_3x1, &bounds,
                            grayBuf.data(), static_cast<UINT32>(needed)))) {
                        continue;
                    }

                    res.threadIdx = threadIdx;
                    res.offset = arena.size();
                    res.w = gw;
                    res.h = gh;
                    res.xoffset = static_cast<int16_t>(bounds.left);
                    // BMText draws with bottom-left anchor in Y-up space at offset.y = -yoffset * scale.
                    // bounds.bottom is positive below baseline, so place glyph bottom at (descentPx - bounds.bottom).
                    res.yoffset = static_cast<int16_t>(bounds.bottom - descentPx);
                    res.valid = true;
                    res.empty = false;

                    arena.resize(res.offset + pixelCount);
                    uint8_t* dst = arena.data() + res.offset;
                    uint8_t const* src = grayBuf.data();
                    for (size_t i = 0; i < pixelCount; ++i) {
                        uint32_t sum = src[i * 3 + 0] + src[i * 3 + 1] + src[i * 3 + 2];
                        dst[i] = static_cast<uint8_t>((sum + 1u) / 3u);
                    }
                }
            });

        scheduler.AddTaskSetToPipe(&rasterTask);
        scheduler.WaitforTask(&rasterTask);

        constexpr int32_t cPageSize = 4096;
        constexpr int32_t cPad = 8;
        constexpr uint32_t cMipLevels = 4; // 128 -> 64 -> 32 -> 16
        std::vector<uint8_t> pageBuf(static_cast<size_t>(cPageSize) * cPageSize, 0);
        int32_t penX = cPad;
        int32_t penY = cPad;
        int32_t rowH = 0;

        std::vector<std::pair<char32_t, uint8_t>> glyphPages;
        glyphPages.reserve(uniqueChars.size());

        auto flushPage = [&](bool clearAfter) -> uint8_t {
            auto tex = MakeShared<Texture>(
                LoadTexture(pageBuf.data(), cPageSize, cPageSize, TextureFormat::R8, cMipLevels));
            tex->SetParm(TextureFilter::Linear, TextureWrap::Clamp);
            auto pageIdx = static_cast<uint8_t>(texs.len);
            texs.Emplace(std::move(tex));
            if (clearAfter) {
                std::fill(pageBuf.begin(), pageBuf.end(), uint8_t{ 0 });
            }
            penX = cPad;
            penY = cPad;
            rowH = 0;
            return pageIdx;
        };

        for (size_t idx = 0; idx < uniqueChars.size(); ++idx) {
            GlyphResult const& res = results[idx];
            if (!res.valid) continue;
            char32_t ch = uniqueChars[idx];

            BMFontChar bc{};
            bc.xadvance = res.xadvance;

            if (res.empty) {
                // Empty glyph (e.g. space): keep (x=1,y=0,w=1,h=1) so BMFont::Get treats it as present.
                bc.x = 1;
                bc.y = 0;
                bc.width = 1;
                bc.height = 1;
                bc.xoffset = 0;
                bc.yoffset = 0;
                bc.page = 0;
                charMap[static_cast<uint32_t>(ch)] = bc;
                if (ch < 256) charArray[ch] = bc;
                glyphPages.emplace_back(ch, uint8_t{ 0 });
                continue;
            }

            if (penX + res.w + cPad > cPageSize) {
                penX = cPad;
                penY += rowH + cPad;
                rowH = 0;
            }
            if (penY + res.h + cPad > cPageSize) {
                uint8_t completedPage = flushPage(true);
                for (auto& [pch, pg] : glyphPages) {
                    if (pg == 255) pg = completedPage;
                }
            }

            uint8_t const* srcPixels = threadArenas[res.threadIdx].data() + res.offset;
            for (int32_t y = 0; y < res.h; ++y) {
                uint8_t const* srcRow = srcPixels + static_cast<size_t>(y) * res.w;
                uint8_t* dstRow = pageBuf.data() + static_cast<size_t>(penY + y) * cPageSize + penX;
                std::memcpy(dstRow, srcRow, static_cast<size_t>(res.w));
            }

            bc.x = static_cast<uint16_t>(penX);
            bc.y = static_cast<uint16_t>(penY);
            bc.width = static_cast<uint16_t>(res.w);
            bc.height = static_cast<uint16_t>(res.h);
            bc.xoffset = res.xoffset;
            bc.yoffset = res.yoffset;
            bc.page = 255;
            charMap[static_cast<uint32_t>(ch)] = bc;
            if (ch < 256) charArray[ch] = bc;
            glyphPages.emplace_back(ch, uint8_t{ 255 });

            penX += res.w + cPad;
            rowH = std::max(rowH, res.h);
        }

        uint8_t lastPage = flushPage(false);
        for (auto& [pch, pg] : glyphPages) {
            uint8_t finalPage = (pg == 255) ? lastPage : pg;
            auto& c = charMap[static_cast<uint32_t>(pch)];
            c.page = finalPage;
            c.texId = texs[finalPage].pointer;
            if (pch < 256) charArray[pch] = c;
        }
    }

    void BMFont::FillSystemFont(int32_t fontSize, std::filesystem::path const& whitelistPath, wchar_t const* faceName) {
        auto bytes = ReadAllBytes(whitelistPath);
        std::u32string u32;
        StringU8ToU32(u32, std::string_view(reinterpret_cast<char const*>(bytes.buf), bytes.len));
        FillSystemFont(fontSize, std::u32string_view(u32), faceName);
        fullPath = whitelistPath.string();
    }
#endif

}
