// Build-time generator. Encode the 12-second filtered surf loop as Ogg Opus.
#include "random.h"
#include <ogg/ogg.h>
#include <opus.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <numbers>
#include <stdexcept>

namespace {
constexpr int rate = 16000, count = rate * 12, frame = rate / 50;
using Samples = std::array<int16_t, frame>;

struct Surf {
    water::Random noise{68201};
    double sand{}, wash{}, offshore{};
    int16_t sample(int i) {
        if (i >= count) return 0;
        double phase = i * 2. * std::numbers::pi / count;
        double wave = .5 + .5 * cos(phase * 3. + .43 * sin(phase * 2.));
        double gust = .5 + .5 * sin(phase * 5. - 1.4);
        double x = noise.range(-1, 1);
        sand += .41 * (x - sand);
        wash += .08 * (x - wash);
        offshore += .016 * (x - offshore);
        double value =
            (sand - wash) * (.054 + .26 * wave * wave) + wash * (.23 + .46 * wave) + offshore * (.61 + .54 * gust);
        double edge = std::min(1., std::min(i, count - 1 - i) / 375.);
        return int16_t(std::clamp(int(value * 28000. * edge), -32767, 32767));
    }
};
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    std::ofstream output(argv[1], std::ios::binary);
    int error{};
    auto enc = opus_encoder_create(rate, 1, OPUS_APPLICATION_AUDIO, &error);
    int lookahead{};
    if (!enc || opus_encoder_ctl(enc, OPUS_SET_BITRATE(24000)) || opus_encoder_ctl(enc, OPUS_SET_VBR(0)) ||
        opus_encoder_ctl(enc, OPUS_GET_LOOKAHEAD(&lookahead)))
        return 2;
    ogg_stream_state stream{};
    if (ogg_stream_init(&stream, 68201) != 0) return 3;
    ogg_int64_t number = 0;
    auto emit = [&](unsigned char* bytes, int length, ogg_int64_t end, bool last) {
        ogg_packet p{bytes, length, number == 0, last, end, number};
        if (ogg_stream_packetin(&stream, &p)) throw std::runtime_error("Invalid Opus packet");
        ++number;
        ogg_page page{};
        while ((number <= 2 || last) ? ogg_stream_flush(&stream, &page) : ogg_stream_pageout(&stream, &page)) {
            output.write(reinterpret_cast<char*>(page.header), page.header_len);
            output.write(reinterpret_cast<char*>(page.body), page.body_len);
        }
    };
    // Ogg granule positions and pre-skip always use a 48 kHz clock.
    unsigned char head[19] = {'O', 'p', 'u', 's', 'H', 'e', 'a', 'd', 1, 1, 0, 0, 0x80, 0x3e};
    head[10] = uint8_t(lookahead * 3);
    head[11] = uint8_t((lookahead * 3) >> 8);
    unsigned char tags[20] = {'O', 'p', 'u', 's', 'T', 'a', 'g', 's', 4, 0, 0, 0, 'x', 'x', '1', '2'};
    emit(head, sizeof(head), 0, false);
    emit(tags, sizeof(tags), 0, false);
    Surf surf;
    Samples pcm;
    unsigned char bytes[1024];
    for (int i = 0; i < count + lookahead; i += frame) {
        for (int j = 0; j < frame; j++) pcm[j] = surf.sample(i + j);
        int size = opus_encode(enc, pcm.data(), frame, bytes, sizeof(bytes));
        if (size < 0) return 4;
        emit(bytes, size, 3 * std::min(i + frame, count + lookahead), i + frame >= count + lookahead);
    }
    ogg_stream_clear(&stream);
    opus_encoder_destroy(enc);
    output.close();
    return output ? 0 : 5;
}
