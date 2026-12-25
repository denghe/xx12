#pragma once
#include <array>
#include <cstdint>

namespace terra {

// Save IDs are stable. Append new rows; never reorder existing materials.
enum Cell : uint8_t { Sky, Cave, Surface, Copper, Iron, Silver, Gold, Dirt };
constexpr bool Empty(Cell c) { return c == Sky || c == Cave; }
enum Edge { Top = 1, Bottom = 2, Left = 4, Right = 8 };
enum class Pattern { Air, Rock, Grass, Metal, Bands, Gem, Crystal, Geode };
struct Material {
    char const* name;
    Pattern pattern;
    uint32_t base, accent;
};
inline constexpr Material materials[]{
    {"天空", Pattern::Air, 0x87dbeb, 0xffffff},
    {"洞穴", Pattern::Rock, 0x201b34, 0x322a49},
    {"草皮", Pattern::Grass, 0x965637, 0x84c934},
    {"铜矿", Pattern::Metal, 0x663d37, 0xff8841},
    {"铁矿", Pattern::Metal, 0x433747, 0x91abc5},
    {"银矿", Pattern::Metal, 0x39445d, 0xd9f4ff},
    {"金矿", Pattern::Metal, 0x70442b, 0xffc528},
    {"泥土", Pattern::Rock, 0x90513b, 0xc87b4c},
    {"赤砂岩", Pattern::Bands, 0xab5037, 0xec9752},
    {"灰页岩", Pattern::Bands, 0x545168, 0x928797},
    {"石灰岩", Pattern::Rock, 0x928176, 0xe3ca9d},
    {"紫斑岩", Pattern::Rock, 0x664568, 0xb57797},
    {"孔雀岩", Pattern::Bands, 0x23595c, 0x50b399},
    {"青板岩", Pattern::Bands, 0x36496b, 0x699bc3},
    {"玄武岩", Pattern::Rock, 0x39384d, 0x646282},
    {"绯红岩", Pattern::Rock, 0x803549, 0xcc5260},
    {"蜜蜡岩", Pattern::Bands, 0x97542a, 0xf1af46},
    {"霜纹岩", Pattern::Bands, 0x436882, 0x9fdee6},
    {"黑曜岩", Pattern::Rock, 0x302b47, 0x815ca0},
    {"熔渣岩", Pattern::Bands, 0x592e39, 0xcc5032},
    {"黄铁矿", Pattern::Metal, 0x52412b, 0xe4da70},
    {"钛矿", Pattern::Metal, 0x3d365a, 0xbcabed},
    {"硫磺", Pattern::Metal, 0x594d20, 0xfff139},
    {"朱砂", Pattern::Metal, 0x542a40, 0xff4935},
    {"钴矿", Pattern::Metal, 0x242b58, 0x497aff},
    {"镍矿", Pattern::Metal, 0x384744, 0xa7d798},
    {"铂矿", Pattern::Metal, 0x363d54, 0xffeee0},
    {"秘银", Pattern::Metal, 0x164063, 0x50edff},
    {"玫瑰金", Pattern::Metal, 0x632f43, 0xff97a1},
    {"星陨铁", Pattern::Metal, 0x343057, 0x9085ff},
    {"翠铜矿", Pattern::Metal, 0x22454a, 0x2ee4af},
    {"熔火矿", Pattern::Metal, 0x60283d, 0xff6925},
    {"红宝石", Pattern::Gem, 0x521535, 0xff174e},
    {"蓝宝石", Pattern::Gem, 0x1b255a, 0x236aff},
    {"祖母绿", Pattern::Gem, 0x0d4440, 0x21eb87},
    {"黄玉", Pattern::Gem, 0x66341e, 0xffad17},
    {"钻石", Pattern::Gem, 0x345068, 0xb4fcff},
    {"紫水晶", Pattern::Gem, 0x411e60, 0xad51ff},
    {"海蓝宝", Pattern::Gem, 0x174462, 0x12deff},
    {"粉碧玺", Pattern::Gem, 0x5c2350, 0xff56ba},
    {"橄榄石", Pattern::Gem, 0x354622, 0xa0ee21},
    {"石榴石", Pattern::Gem, 0x511936, 0xe0243c},
    {"日光石", Pattern::Gem, 0x602729, 0xff7330},
    {"月光石", Pattern::Gem, 0x403967, 0xb0bcff},
    {"绿松石", Pattern::Gem, 0x165058, 0x31f7da},
    {"黑欧泊", Pattern::Geode, 0x2a1b48, 0x30eabf},
    {"火玛瑙", Pattern::Geode, 0x601c33, 0xff7627},
    {"蓝纹玛瑙", Pattern::Geode, 0x1a315e, 0x53c8ff},
    {"冰晶", Pattern::Crystal, 0x244464, 0x73ecff},
    {"雷鸣晶", Pattern::Crystal, 0x392457, 0x8b62ff},
    {"蔷薇晶", Pattern::Crystal, 0x632247, 0xff669b},
    {"流萤晶", Pattern::Crystal, 0x21432e, 0xb1ff42},
    {"熔心晶", Pattern::Crystal, 0x572733, 0xff4d18},
    {"龙血晶", Pattern::Crystal, 0x501937, 0xff1356},
    {"薄荷晶", Pattern::Crystal, 0x124348, 0x24ffb9},
    {"日冕晶", Pattern::Crystal, 0x5f3229, 0xffdc34},
    {"深海晶", Pattern::Crystal, 0x172958, 0x298cff},
    {"极光晶", Pattern::Crystal, 0x233962, 0x05efef},
    {"星云晶", Pattern::Crystal, 0x411954, 0xfa42ff},
    {"白昼晶", Pattern::Crystal, 0x534459, 0xfff4bd},
    {"紫晶洞", Pattern::Geode, 0x331c59, 0xce6bff},
    {"萤石洞", Pattern::Geode, 0x1d4156, 0x33ff95},
    {"琥珀洞", Pattern::Geode, 0x5d2f29, 0xffc136},
    {"星环晶洞", Pattern::Geode, 0x242051, 0xff60b1},
};
constexpr int firstRock = 8, firstMetal = 20, firstGem = 32, firstCrystal = 48;
constexpr int materialCount = std::size(materials), cellCount = 256;
constexpr Cell MaterialId(Cell c) { return c < materialCount ? c : Dirt; }
constexpr int variants = 8, atlasCols = 16 * variants;
static_assert(materialCount <= cellCount && cellCount * atlasCols <= 65536);

// File order: header, tightly packed BC6H atlas levels (64 down to 4),
// one RGBA8 average color per material, then the BC6H sky.
constexpr int tilePixels = 64, levels = 5, skyWidth = 2048, skyHeight = 184;
constexpr int atlasWidth = atlasCols * tilePixels, atlasHeight = materialCount * tilePixels;
constexpr int overviewPaletteBytes = materialCount * 4;
constexpr std::array<uint32_t, 8> assetHeader{0x41525254, 2, atlasWidth, atlasHeight, tilePixels, levels, skyWidth, skyHeight};
constexpr char assetName[] = "terra.bc6h";

} // namespace terra
