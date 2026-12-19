#include "xx_bmfont.h"
#include "xx_file.h"
#include "xx_gamebase.h"
#include <unordered_set>

#ifdef _WIN32
#include <windows.h>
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

        HDC hdc = CreateCompatibleDC(nullptr);
        if (!hdc) return;
        auto dcGuard = MakeScopeGuard([hdc] { DeleteDC(hdc); });

        HFONT hFont = CreateFontW(
            -fontSize, 0, 0, 0, FW_NORMAL,
            FALSE, FALSE, FALSE,
            DEFAULT_CHARSET,
            OUT_TT_PRECIS,
            CLIP_DEFAULT_PRECIS,
            ANTIALIASED_QUALITY,
            DEFAULT_PITCH | FF_DONTCARE,
            faceName);
        if (!hFont) return;
        auto fontGuard = MakeScopeGuard([hFont] { DeleteObject(hFont); });

        HGDIOBJ oldFont = SelectObject(hdc, hFont);
        auto oldFontGuard = MakeScopeGuard([hdc, oldFont] { SelectObject(hdc, oldFont); });

        TEXTMETRICW tm{};
        GetTextMetricsW(hdc, &tm);
        lineHeight = static_cast<uint16_t>(std::max<LONG>(tm.tmHeight, fontSize));

        // Deduplicate BMP codepoints while preserving order.
        std::vector<char32_t> uniqueChars;
        std::unordered_set<char32_t> seen;
        uniqueChars.reserve(chars.size());
        for (char32_t ch : chars) {
            if (ch == U'\r' || ch == U'\n' || ch == U'\t' || ch == 0xFEFF || ch > 0xFFFF) continue;
            if (seen.insert(ch).second) uniqueChars.push_back(ch);
        }
        if (seen.insert(U' ').second) uniqueChars.push_back(U' ');

        constexpr int32_t cPageSize = 4096;
        constexpr int32_t cPad = 2;
        std::vector<uint8_t> pageBuf(static_cast<size_t>(cPageSize) * cPageSize * 4, 0);
        int32_t penX = cPad;
        int32_t penY = cPad;
        int32_t rowH = 0;

        std::vector<std::pair<char32_t, uint8_t>> glyphPages;
        glyphPages.reserve(uniqueChars.size());

        auto flushPage = [&](bool clearAfter) -> uint8_t {
            auto tex = MakeShared<GLTexture>(
                LoadGLTexture(pageBuf.data(), cPageSize, cPageSize, GL_RGBA));
            tex->SetParm(GL_LINEAR, GL_CLAMP_TO_EDGE);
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

        MAT2 mat2{};
        mat2.eM11.value = 1;
        mat2.eM22.value = 1;

        size_t const initialScratch = std::max<size_t>(65536, static_cast<size_t>(std::max(fontSize, 1)) * std::max(fontSize, 1) * 2);
        std::vector<uint8_t> grayBuf(initialScratch);

        for (char32_t ch : uniqueChars) {
            GLYPHMETRICS gm{};
            // Fast path: single GetGlyphOutlineW call into preallocated scratch buffer.
            DWORD got = GetGlyphOutlineW(
                hdc, static_cast<UINT>(ch), GGO_GRAY8_BITMAP,
                &gm, static_cast<DWORD>(grayBuf.size()), grayBuf.data(), &mat2);
            if (got == GDI_ERROR) {
                DWORD needed = GetGlyphOutlineW(
                    hdc, static_cast<UINT>(ch), GGO_GRAY8_BITMAP,
                    &gm, 0, nullptr, &mat2);
                if (needed == GDI_ERROR) continue;
                if (needed > 0) {
                    if (needed > grayBuf.size()) grayBuf.resize(needed);
                    got = GetGlyphOutlineW(
                        hdc, static_cast<UINT>(ch), GGO_GRAY8_BITMAP,
                        &gm, needed, grayBuf.data(), &mat2);
                    if (got == GDI_ERROR) continue;
                } else {
                    got = 0;
                }
            }

            BMFontChar bc{};
            bc.xadvance = static_cast<int16_t>(gm.gmCellIncX);

            if (got == 0 || gm.gmBlackBoxX == 0 || gm.gmBlackBoxY == 0) {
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

            int32_t gw = static_cast<int32_t>(gm.gmBlackBoxX);
            int32_t gh = static_cast<int32_t>(gm.gmBlackBoxY);
            if (penX + gw + cPad > cPageSize) {
                penX = cPad;
                penY += rowH + cPad;
                rowH = 0;
            }
            if (penY + gh + cPad > cPageSize) {
                uint8_t completedPage = flushPage(true);
                for (auto& [pch, pg] : glyphPages) {
                    if (pg == 255) pg = completedPage;
                }
            }

            int32_t srcStride = (gw + 3) & ~3;
            for (int32_t y = 0; y < gh; ++y) {
                uint8_t const* srcRow = grayBuf.data() + static_cast<size_t>(y) * srcStride;
                uint8_t* dstRow = pageBuf.data() + (static_cast<size_t>(penY + y) * cPageSize + penX) * 4;
                for (int32_t x = 0; x < gw; ++x) {
                    uint8_t a = static_cast<uint8_t>(std::min<uint32_t>(255, static_cast<uint32_t>(srcRow[x]) * 255u / 64u));
                    dstRow[x * 4 + 0] = a;
                    dstRow[x * 4 + 1] = a;
                    dstRow[x * 4 + 2] = a;
                    dstRow[x * 4 + 3] = a;
                }
            }

            bc.x = static_cast<uint16_t>(penX);
            bc.y = static_cast<uint16_t>(penY);
            bc.width = static_cast<uint16_t>(gw);
            bc.height = static_cast<uint16_t>(gh);
            bc.xoffset = static_cast<int16_t>(gm.gmptGlyphOrigin.x);
            // BMText draws with bottom-left anchor in Y-up space at offset.y = -yoffset * scale.
            // Place glyph bottom at (tmDescent + bearingY - gh) above the line box bottom.
            bc.yoffset = static_cast<int16_t>(gh - gm.gmptGlyphOrigin.y - tm.tmDescent);
            bc.page = 255;
            charMap[static_cast<uint32_t>(ch)] = bc;
            if (ch < 256) charArray[ch] = bc;
            glyphPages.emplace_back(ch, uint8_t{ 255 });

            penX += gw + cPad;
            rowH = std::max(rowH, gh);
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
