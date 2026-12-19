#include <xx_zstd.h>
#include <zstd.h>

namespace xx {

    // .exe + 320k (kept in its own TU so decompress-only binaries don't link zstd compressor)
    void ZstdCompress(Span src, Data& dst, int level, bool doShrink) {
        auto req = ZSTD_compressBound(src.len);
        dst.Resize(req);
        dst.len = ZSTD_compress(dst.buf, dst.cap, src.buf, src.len, level);
        if (doShrink) {
            dst.Shrink();
        }
    }

}
