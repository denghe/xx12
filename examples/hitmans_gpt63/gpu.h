#pragma once
#include "movie.h"
#include <cstdint>
#include <vector>

namespace hit {

struct GpuDraw {
    int texture{};
    float x0{}, y0{}, x1{}, y1{}, x2{}, y2{}; // world logical corners: TL, TR, BL
    Color color;
};

struct GpuPass {
    int writeTarget{}; // >= 0: render mask content into that mask target; -1: render scene
    int sampleMask{};  // >= 0: sample that mask target; -1: no mask
    std::vector<GpuDraw> draws;
};

struct GpuFrame {
    std::vector<GpuPass> passes;
    int maskCount{};
    bool edgeFill{};
};

void collectGpuFrame(float alpha, GpuFrame& out);
int gpuPictureCount();
struct GpuBaseImage {
    int w{}, h{}, stride{};
    uint32_t const* px{};
};
bool gpuPictureBase(int index, GpuBaseImage& out);
void releaseCpuArtData();

bool gpuInit();
void gpuEnsureTargets(int width, int height, int maskCount);
void gpuSubmit(GpuFrame const& frame, float windowWidth, float windowHeight, float scale);

}
