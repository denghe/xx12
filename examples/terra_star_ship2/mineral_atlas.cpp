#include "minerals.h"
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <process.h>
#include <vector>
#include <zstd.h>
#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "../../stb/stb_image.h"
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "../../stb/deprecated/stb_image_resize2.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../stb/stb_image_write.h"

namespace {
using namespace terra_star;
using namespace terra_star::minerals;
struct Color { float r, g, b; };
struct Pixel { uint8_t r, g, b, a; };
static_assert(sizeof(Pixel) == 4);
using Image = std::vector<Pixel>;
constexpr int sheetCount = 6, perSheet = 8, groundSheets = 4;
static_assert(groundSheets*4 == columns*columns);

Color RGB(uint32_t c) { return {float(c>>16), float((c>>8)&255), float(c&255)}; }
Color operator*(Color a, float t) { return {a.r*t,a.g*t,a.b*t}; }
Color operator+(Color a, Color b) { return {a.r+b.r,a.g+b.g,a.b+b.b}; }
Color Mix(Color a, Color b, float t) { return a*(1-t)+b*t; }
uint8_t Byte(float f) { return uint8_t(std::clamp(f+.5f,0.f,255.f)); }
Pixel Pack(Color c, float a=1) { return {Byte(c.r*a),Byte(c.g*a),Byte(c.b*a),Byte(255*a)}; }

Color RGB(Pixel p) { return {float(p.r),float(p.g),float(p.b)}; }

// Quilt a row of overlapping patches into a loop, including the last/first
// join. Use the same operation on the finished rows in the other direction.
constexpr int patches = 3, overlap = 96;
constexpr int patchSize = (frameSize+patches-1)/patches + overlap;
Image Stitch(std::array<Image,patches> const& strips, int length, bool vertical) {
    Image result(frameSize*length);
    auto index = [=](int across, int along, int pitch) {
        return vertical ? across*length+along : along*pitch+across;
    };
    // Find the connected minimum squared-color-error cut through the overlap.
    // A narrow feather hides the cut without blurring the rest of the art.
    std::vector<std::array<int,overlap>> cost(length);
    constexpr int margin = 6;
    for (int k=0; k<patches; ++k) {
        int prev = (k+patches-1)%patches;
        auto stepSize = [](int i) { return (i+1)*frameSize/patches - i*frameSize/patches; };
        int start = k*frameSize/patches, step = stepSize(k), prevStep = stepSize(prev);
        // At the top wrap, continue the bottom row one cell to the left.
        // The shader and debris advance the lookup by that cell each period.
        auto previous = [&](int x, int y) {
            if (vertical && k==0) y = (y+length-size)%length;
            return strips[prev][index(prevStep+x,y,patchSize)];
        };
        auto& right = strips[k];
        for (int y=0; y<length; ++y) {
            cost[y].fill(INT_MAX);
            for (int x=margin; x<overlap-margin; ++x) {
                auto a = previous(x,y), b = right[index(x,y,patchSize)];
                int r=a.r-b.r, g=a.g-b.g, blue=a.b-b.b;
                int error = r*r+g*g+blue*blue;
                // The vertical pass crosses an already cyclic row. Pin both
                // endpoints to the same cut so the seam closes at the wrap.
                if (vertical && !y && x!=overlap/2) error = 1<<29;
                if (y) {
                    auto& p = cost[y-1];
                    error += std::min({p[x-1],p[x],p[x+1]});
                }
                cost[y][x] = error;
            }
        }
        auto const& last = cost.back();
        int cut = vertical ? overlap/2 : int(std::min_element(last.begin(),last.end())-last.begin());
        for (int y=length-1; y>=0; --y) {
            for (int x=0; x<step; ++x) {
                auto p = right[index(x,y,patchSize)];
                if (x<cut+margin) {
                    auto q = previous(x,y);
                    float t = std::max(0.f, float(x-cut+margin)/(2*margin));
                    p = Pack(Mix(RGB(q),RGB(p),t));
                }
                result[index(start+x,y,frameSize)] = p;
            }
            if (y) {
                auto& p = cost[y-1];
                cut = int(std::min_element(p.begin()+cut-1,p.begin()+cut+2)-p.begin());
            }
        }
    }
    return result;
}

// The RGB gem sheet has a white matte. Visit only the exterior so the
// specular whites inside each stone's dark outline remain opaque.
void RemoveMatte(Image& pixels, int w, int h) {
    std::vector<int> stack;
    auto visit = [&](int i) {
        auto& p = pixels[i];
        if (std::min({p.r,p.g,p.b}) > 170) {
            p = {};
            stack.push_back(i);
        }
    };
    visit(0);
    while (!stack.empty()) {
        int i = stack.back();
        stack.pop_back();
        if (i%w) visit(i-1);
        if (i%w < w-1) visit(i+1);
        if (i >= w) visit(i-w);
        if (i < (h-1)*w) visit(i+w);
    }
}

struct Sheet {
    Image pixels;
    int w{}, h{};

    enum class Kind { Ground, Treasures };
    void Load(std::filesystem::path const& path, Kind kind) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        auto length = file.tellg();
        if (length <= 0 || length > INT_MAX) throw std::runtime_error("invalid sheet file: " + path.filename().string());
        std::vector<uint8_t> data(static_cast<size_t>(length));
        file.seekg(0);
        if (!file.read(reinterpret_cast<char*>(data.data()), data.size())) throw std::runtime_error("cannot read mineral sheet");
        int channels;
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> decoded(
            stbi_load_from_memory(data.data(), int(data.size()), &w, &h, &channels, 4), stbi_image_free);
        if (!decoded || (channels != 3 && channels != 4)) throw std::runtime_error("expected an RGB or RGBA mineral sheet");
        pixels.resize(size_t(w)*h);
        std::memcpy(pixels.data(), decoded.get(), pixels.size()*sizeof(Pixel));
        if (kind == Kind::Ground) {
            if (w != h || w < 1024 || w%2 || std::any_of(pixels.begin(),pixels.end(),[](Pixel p){return p.a!=255;}))
                throw std::runtime_error("expected a 2 by 2 opaque ground sheet");
            return;
        }
        if (w != 2*h || h < 512) throw std::runtime_error("expected a 4 by 2 treasure sheet");
        if (channels == 3) RemoveMatte(pixels,w,h);
        for (auto& p : pixels) p = Pack({float(p.r),float(p.g),float(p.b)}, p.a < 32 ? 0.f : p.a/255.f);
    }

    Image Ground(int slot) const {
        // Skip the painted quadrant boundaries. Normalize the source scale so
        // replacing a sheet with a larger original keeps the same grain size.
        constexpr int n = 576;
        int inset = w/64, side = w/2-2*inset;
        int left = slot%2*(w/2)+inset, top = slot/2*(h/2)+inset;
        Image source(n*n);
        if (!stbir_resize_uint8_linear(reinterpret_cast<uint8_t const*>(pixels.data()+top*w+left),side,side,w*4,
                                       reinterpret_cast<uint8_t*>(source.data()),n,n,n*4,STBIR_RGBA_PM))
            throw std::runtime_error("ground resize failed");
        std::array<Image,patches> rows, pieces;
        for (int row=0; row<patches; ++row) {
            for (int col=0; col<patches; ++col) {
                // Stratified offsets cover all parts of the image, keeping
                // the lighting and the direction of sediment layers intact.
                int x0 = (col+row*2)%patches*(n-patchSize)/(patches-1);
                int y0 = (row+col)%patches*(n-patchSize)/(patches-1);
                pieces[col].resize(patchSize*patchSize);
                for (int y=0; y<patchSize; ++y)
                    std::copy_n(source.data()+(y0+y)*n+x0,patchSize,pieces[col].data()+y*patchSize);
            }
            rows[row] = Stitch(pieces,patchSize,false);
        }
        return Stitch(rows,frameSize,true);
    }

    Image Cut(int slot) const {
        int row = slot/4, col = slot%4;
        int top = row*h/2, bottom = (row+1)*h/2;
        // The fire agate crosses the nominal midline of the fourth sheet.
        // Find a clear column near each divider instead of slicing a stone.
        auto divider = [&](int k) {
            if (!k || k == 4) return k*w/4;
            for (int d=0; d<w/32; ++d) for (int sign : {-1,1}) {
                int x = k*w/4 + d*sign;
                int y = top;
                while (y < bottom && !pixels[y*w+x].a) ++y;
                if (y == bottom) return x;
            }
            throw std::runtime_error("touching treasure columns");
        };
        int left = divider(col), right = divider(col+1);
        int x0 = right, x1 = left, y0 = bottom, y1 = top, area = 0;
        for (int y=top; y<bottom; ++y) for (int x=left; x<right; ++x) {
            if (!pixels[y*w+x].a) continue;
            x0 = std::min(x0,x); x1 = std::max(x1,x+1);
            y0 = std::min(y0,y); y1 = std::max(y1,y+1);
            ++area;
        }
        if (area < (right-left)*(bottom-top)/5 || x0==left || x1==right || y0==top || y1==bottom)
            throw std::runtime_error("empty or clipped treasure frame");

        constexpr int n = jewel::size;
        // Retain a transparent border for the filter, rotation and contact shadow.
        int sw = x1-x0+2, sh = y1-y0+2;
        float scale = .69f*n/std::max(sw,sh);
        int dw = int(std::round(sw*scale)), dh = int(std::round(sh*scale));
        Image frame(n*n);
        auto src = pixels.data()+(y0-1)*w+x0-1;
        auto dst = frame.data()+(n-dh)/2*n+(n-dw)/2;
        if (!stbir_resize_uint8_linear(reinterpret_cast<uint8_t const*>(src),sw,sh,w*4,
                                      reinterpret_cast<uint8_t*>(dst),dw,dh,n*4,STBIR_RGBA_PM))
            throw std::runtime_error("treasure resize failed");
        for (auto& p : frame) {
            p.r = std::min(p.r,p.a); p.g = std::min(p.g,p.a); p.b = std::min(p.b,p.a);
        }
        return frame;
    }
};

void Store(Image& dest, Image const& frame, int n, int e, int pitch, int left, int top) {
    for (int y=-e; y<n+e; ++y) for (int x=-e; x<n+e; ++x)
        dest[(top+y)*pitch+left+x] = frame[std::clamp(y,0,n-1)*n+std::clamp(x,0,n-1)];
}

void Shrink(Image& frame, int n) {
    for (int y=0; y<n; y+=2) for (int x=0; x<n; x+=2) {
        auto p = &frame[y*n+x];
        auto avg = [=](uint8_t Pixel::*channel) {
            return uint8_t((p[0].*channel + p[1].*channel + p[n].*channel + p[n+1].*channel + 2)/4);
        };
        frame[(y/2)*(n/2)+x/2] = {avg(&Pixel::r),avg(&Pixel::g),avg(&Pixel::b),avg(&Pixel::a)};
    }
}

std::vector<uint8_t> EncodeBC7(Image const& image, int w, int h,
                               std::filesystem::path const& texconv,
                               std::filesystem::path const& temp, std::string const& name) {
    auto png = temp / (name + ".png");
    auto dds = temp / (name + ".dds");
    if (!stbi_write_png(png.string().c_str(), w, h, 4, image.data(), w*4))
        throw std::runtime_error("cannot write temporary BC7 PNG");
    auto texconvString = texconv.wstring();
    auto tempString = temp.wstring();
    auto pngString = png.wstring();
    int result = _wspawnl(_P_WAIT, texconvString.c_str(), texconvString.c_str(),
                          L"-f", L"BC7_UNORM", L"-m", L"1", L"-y", L"-o",
                          tempString.c_str(), pngString.c_str(), nullptr);
    if (result != 0)
        throw std::runtime_error("texconv failed while encoding BC7");
    std::ifstream file(dds, std::ios::binary | std::ios::ate);
    auto length = file.tellg();
    if (length < 148) throw std::runtime_error("texconv produced an invalid DDS");
    std::vector<uint8_t> data(static_cast<size_t>(length));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(data.data()), data.size()))
        throw std::runtime_error("cannot read texconv DDS output");
    file.close();
    auto u32 = [&](size_t offset) {
        return uint32_t(data[offset]) | (uint32_t(data[offset+1])<<8) |
               (uint32_t(data[offset+2])<<16) | (uint32_t(data[offset+3])<<24);
    };
    // DDS magic + header + DX10 header. BC7 output uses DXGI_FORMAT_BC7_UNORM.
    if (u32(0) != 0x20534444u || u32(4) != 124 || u32(128) != 98 ||
        u32(12) != uint32_t(h) || u32(16) != uint32_t(w)) {
        // The checks below provide a useful failure for a changed texconv format.
        throw std::runtime_error("texconv DDS is not BC7_UNORM");
    }
    auto bytes = size_t((w+3)/4) * size_t((h+3)/4) * 16;
    if (data.size() != 148 + bytes) throw std::runtime_error("unexpected BC7 DDS size");
    std::filesystem::remove(png);
    std::filesystem::remove(dds);
    return {data.begin()+148, data.end()};
}

void Bake(std::ofstream& out, wchar_t** sheets, std::filesystem::path const& texconv,
          std::filesystem::path const& output) {
    std::array<Image,levels> ground;
    std::array<Image,jewel::levels> jewels;
    std::array<Pixel,terra::materialCount> palette{};
    for (int l=0; l<levels; ++l) ground[l].resize((width>>l)*(height>>l));
    for (int l=0; l<jewel::levels; ++l) jewels[l].resize((jewel::width>>l)*(jewel::height>>l));
    Sheet sheet;
    std::array<Color,groundSheets*4> groundColors{};
    for (int slot=0; slot<groundColors.size(); ++slot) {
        if (slot%4 == 0) sheet.Load(sheets[sheetCount+slot/4],Sheet::Kind::Ground);
        auto frame = sheet.Ground(slot%4);
        for (int l=0; l<levels; ++l) {
            int n = frameSize>>l;
            Store(ground[l],frame,n,extrude>>l,width>>l,((slot%columns)*stride+extrude)>>l,((slot/columns)*stride+extrude)>>l);
            if (l+1<levels) Shrink(frame,n);
            else {
                Color total{};
                for (int i=0; i<n*n; ++i) total = total + RGB(frame[i]);
                groundColors[slot] = total*(1.f/(n*n));
            }
        }
    }
    int sample = 0;
    for (int id=1; id<terra::materialCount; ++id) {
        auto cell = terra::Cell(id);
        auto average = groundColors[groundSlots[id]];
        if (cell == terra::Cave) average = average*.5f;
        if (HasTreasure(cell)) {
            if (sample >= sheetCount*perSheet) throw std::runtime_error("missing treasure artwork");
            if (sample%perSheet == 0) sheet.Load(sheets[sample/perSheet],Sheet::Kind::Treasures);
            auto frame = sheet.Cut(sample%perSheet);
            ++sample;
            auto sprite = uint16_t(id*terra::atlasCols);
            for (int l=0; l<jewel::levels; ++l) {
                int n = jewel::size>>l;
                Store(jewels[l], frame, n, jewel::extrude>>l, jewel::width>>l, jewel::X(sprite)>>l, jewel::Y(sprite)>>l);
                if (l+1<jewel::levels) Shrink(frame,n);
                else {
                    Color total{};
                    for (int i=0; i<n*n; ++i) total = total + RGB(frame[i]) + average*(1-frame[i].a/255.f);
                    average = Mix(total*(1.f/(n*n)),RGB(terra::materials[id].accent),.35f);
                }
            }
        }
        palette[id] = Pack(average);
    }
    if (sample != sheetCount*perSheet) throw std::runtime_error("unused treasure artwork");
    auto temp = output;
    temp += L".texconv";
    std::filesystem::remove_all(temp);
    std::filesystem::create_directories(temp);
    out.write(reinterpret_cast<char const*>(header.data()), sizeof(header));
    for (int l=0; l<levels; ++l) {
        int w=width>>l, h=height>>l;
        auto blocks = EncodeBC7(ground[l],w,h,texconv,temp,"ground"+std::to_string(l));
        out.write(reinterpret_cast<char const*>(blocks.data()), blocks.size());
    }
    for (int l=0; l<jewel::levels; ++l) {
        int w=jewel::width>>l, h=jewel::height>>l;
        auto blocks = EncodeBC7(jewels[l],w,h,texconv,temp,"jewel"+std::to_string(l));
        out.write(reinterpret_cast<char const*>(blocks.data()), blocks.size());
    }
    out.write(reinterpret_cast<char const*>(palette.data()), sizeof(palette));
    std::filesystem::remove_all(temp);
}

void CompressZstd(std::filesystem::path const& input) {
    std::ifstream in(input, std::ios::binary | std::ios::ate);
    in.exceptions(std::ios::failbit | std::ios::badbit);
    auto length = static_cast<size_t>(in.tellg());
    std::vector<uint8_t> source(length);
    in.seekg(0);
    in.read(reinterpret_cast<char*>(source.data()), source.size());
    in.close();

    std::vector<uint8_t> compressed(ZSTD_compressBound(source.size()));
    auto result = ZSTD_compress(compressed.data(), compressed.size(),
                                source.data(), source.size(), 19);
    if (ZSTD_isError(result))
        throw std::runtime_error(std::string("zstd compression failed: ") + ZSTD_getErrorName(result));
    compressed.resize(result);

    auto output = input;
    output += L".zst";
    auto temp = output;
    temp += L".tmp";
    std::ofstream out(temp, std::ios::binary);
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.write(reinterpret_cast<char const*>(compressed.data()), compressed.size());
    out.close();
    std::filesystem::remove(output);
    std::filesystem::rename(temp, output);
}
} // namespace

int wmain(int argc, wchar_t** argv) try {
    if (argc != 3 + sheetCount + groundSheets) return 1;
    std::filesystem::path path(argv[1]), temp = path;
    temp += L".tmp";
    std::ofstream out;
    out.exceptions(std::ios::failbit | std::ios::badbit);
    out.open(temp, std::ios::binary);
    Bake(out,argv+2,std::filesystem::path(argv[2+sheetCount+groundSheets]),path);
    out.close();
    std::filesystem::rename(temp,path);
    CompressZstd(path);
    std::printf("Terra Star Ship 2: %d grounds at %dx%d, 48 treasures at %dx%d\n",
                groundSheets*4,frameSize,frameSize,jewel::size,jewel::size);
    return 0;
} catch (std::exception const& e) {
    std::fprintf(stderr,"Mineral atlas: %s\n",e.what());
    return 1;
}
