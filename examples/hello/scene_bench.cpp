#include "pch.h"
#include "game.h"
#include "scene_bench.h"
#include <TaskScheduler.h>

void SceneBench::PhaseStats::Print() const {
	auto calc = [](std::vector<double> v) -> std::tuple<double, double, double> {
		if (v.empty()) return { 0.0, 0.0, 0.0 };
		double sum = 0.0;
		for (auto x : v) sum += x;
		std::sort(v.begin(), v.end());
		double avg = sum / double(v.size());
		double p50 = v[v.size() / 2];
		double p95 = v[std::min(v.size() - 1, (v.size() * 95) / 100)];
		return { avg, p50, p95 };
	};
	auto [sAvg, sP50, sP95] = calc(submitMs);
	auto [fAvg, fP50, fP95] = calc(frameMs);
	double fps = fAvg > 0.0 ? 1000.0 / fAvg : 0.0;
	gg.CoutN(std::format("BENCH {} quads={} frames={} | submit_ms avg={:.3f} p50={:.3f} p95={:.3f} | frame_ms avg={:.3f} p50={:.3f} p95={:.3f} | fps={:.1f}",
		name, quads, submitMs.size(), sAvg, sP50, sP95, fAvg, fP50, fP95, fps));
	xx::CoutFlush();
}

void SceneBench::Init() {
	testCrossover = gg.benchCrossover;
	quadCount = testCrossover ? 3000000 : gg.benchQuads;
	quadScale = gg.benchQuadSize / 8.f;
	testMT = gg.benchMT;
	if (!testCrossover && quadCount >= 1000000) {
		warmupFrames = 10;
		measureFrames = 30;
	}
	stats[0].name = "1tex_st";
	stats[1].name = "256tex_st";
	stats[2].name = "1tex_mt";
	stats[3].name = "256tex_mt";
	phaseCount = testMT ? 4 : 2;
	for (int32_t i = 0; i < phaseCount; ++i) {
		stats[i].quads = quadCount;
		stats[i].submitMs.reserve(measureFrames);
		stats[i].frameMs.reserve(measureFrames);
	}
	if (testMT || testCrossover) {
		enki::TaskSchedulerConfig cfg;
		auto hw = std::thread::hardware_concurrency();
		if (gg.benchThreads > 0) {
			cfg.numTaskThreadsToCreate = static_cast<uint32_t>(std::max(0, gg.benchThreads - 1));
		} else {
			cfg.numTaskThreadsToCreate = std::min(hw > 1 ? hw - 1 : 0u, xx::Shader_Quad::cMaxParallelWorkers);
		}
		scheduler.Initialize(cfg);
		gg.CoutN(std::format("BENCH_THREADS total={} (workers={} + main) hw={} threshold={}",
			cfg.numTaskThreadsToCreate + 1, cfg.numTaskThreadsToCreate, hw, xx::Shader_Quad::cParallelThreshold));
		xx::CoutFlush();
	}
	if (testCrossover) {
		crossStMs.reserve(120);
		crossMtMs.reserve(120);
	}

	textures.reserve(cTexCount);
	uint32_t pixels[8 * 8]{};
	for (int32_t t = 0; t < cTexCount; ++t) {
		auto r = uint8_t((t * 37) & 255);
		auto g = uint8_t((t * 91 + 40) & 255);
		auto b = uint8_t((t * 151 + 80) & 255);
		uint32_t c = (0xFFu << 24) | (uint32_t(b) << 16) | (uint32_t(g) << 8) | uint32_t(r);
		std::fill_n(pixels, 64, c);
		auto tex = xx::MakeShared<xx::Texture>();
		tex->Make({ 8.f, 8.f }, true);
		tex->texture.Upload(pixels, 8 * 4);
		tex->SetParm(xx::TextureFilter::Nearest, xx::TextureWrap::Clamp);
		textures.push_back(std::move(tex));
	}

	positions.resize(quadCount);
	for (int32_t i = 0; i < quadCount; ++i) {
		int32_t col = (i * 3) % 1280;
		int32_t row = ((i / 427) * 3) % 800;
		positions[i] = { float(col), float(row) };
	}

	gg.CoutN(std::format("BENCH_INFO sizeof(Shader_QuadData)={} maxNums={} quads={} quadPx={:.1f}x{:.1f}",
		sizeof(xx::Shader_QuadData), xx::Shader_Quad::maxNums, quadCount, gg.benchQuadSize, gg.benchQuadSize));
	xx::CoutFlush();
}

void SceneBench::Draw() {
	auto now = std::chrono::steady_clock::now();
	double frameMs = 0.0;
	if (hasLastFrame) {
		frameMs = std::chrono::duration<double, std::milli>(now - lastFrameTime).count();
	}
	lastFrameTime = now;
	hasLastFrame = true;

	auto& q = gg.Quad();
	xx::UVRect uv{ 0, 0, 8, 8 };

	if (testCrossover) {
		static constexpr int32_t cSizes[] = { 1000, 2000, 5000, 10000, 20000, 32000, 50000, 100000, 200000, 3000000 };
		static constexpr int32_t cSizeCount = static_cast<int32_t>(std::size(cSizes));
		int32_t n = cSizes[crossIdx];
		int32_t warmup = n >= 1000000 ? 10 : 20;
		int32_t measure = n >= 1000000 ? 30 : 120;
		auto* tex = textures[0].pointer;
		q.batchCap = xx::Shader_Quad::maxNums;

		auto t0 = std::chrono::steady_clock::now();
		if (crossSubPhase == 0) {
			for (int32_t base = 0; base < n; base += xx::Shader_Quad::maxNums) {
				int32_t chunk = std::min(xx::Shader_Quad::maxNums, n - base);
				auto* dst = q.Alloc(tex, chunk);
				for (int32_t k = 0; k < chunk; ++k) {
					dst[k].Fill(uv, positions[base + k], quadScale, 0.f, xx::RGBA8_White);
				}
				q.Commit();
			}
		} else {
			for (int32_t base = 0; base < n; base += xx::Shader_Quad::maxNums) {
				int32_t chunk = std::min(xx::Shader_Quad::maxNums, n - base);
				auto* dst = q.Alloc(tex, chunk);
				enki::TaskSet task(static_cast<uint32_t>(chunk), [&](enki::TaskSetPartition range, uint32_t) {
					for (uint32_t k = range.start; k < range.end; ++k) {
						dst[k].Fill(uv, positions[base + int32_t(k)], quadScale, 0.f, xx::RGBA8_White);
					}
				});
				scheduler.AddTaskSetToPipe(&task);
				scheduler.WaitforTask(&task);
				q.Commit();
			}
		}
		gg.ShaderEnd();
		auto t1 = std::chrono::steady_clock::now();
		double submitUs = std::chrono::duration<double, std::micro>(t1 - t0).count();

		if (frameInPhase >= warmup) {
			if (crossSubPhase == 0) crossStMs.push_back(submitUs);
			else crossMtMs.push_back(submitUs);
		}
		if (++frameInPhase >= warmup + measure) {
			frameInPhase = 0;
			if (++crossSubPhase >= 2) {
				auto avg = [](std::vector<double> const& v) {
					double s = 0.0;
					for (double x : v) s += x;
					return v.empty() ? 0.0 : s / double(v.size());
				};
				double stUs = avg(crossStMs);
				double mtUs = avg(crossMtMs);
				auto totalT = scheduler.GetNumTaskThreads();
				gg.CoutN(std::format("CROSSOVER quads={:7d} | 1T={:8.1f} us | {}T={:8.1f} us | speedup={:.2f}x | faster={}",
					n, stUs, totalT, mtUs, mtUs > 0.0 ? stUs / mtUs : 0.0, mtUs < stUs ? std::format("{}T", totalT) : "1T"));
				xx::CoutFlush();
				crossStMs.clear();
				crossMtMs.clear();
				crossSubPhase = 0;
				if (++crossIdx >= cSizeCount) {
					gg.running = false;
				}
			}
		}
		return;
	}

	auto t0 = std::chrono::steady_clock::now();
	if (phase == 0) {
		auto* tex = textures[0].pointer;
		for (int32_t i = 0; i < quadCount; ++i) {
			q.Alloc(tex, 1)->Fill(uv, positions[i], quadScale, 0.f, xx::RGBA8_White);
		}
	}
	else if (phase == 1) {
		for (int32_t i = 0; i < quadCount; ++i) {
			q.Alloc(textures[i & (cTexCount - 1)].pointer, 1)->Fill(uv, positions[i], quadScale, 0.f, xx::RGBA8_White);
		}
	}
	else if (phase == 2) {
		// 1tex multi-threaded parallel fill of mapped upload chunks
		auto* tex = textures[0].pointer;
		q.batchCap = xx::Shader_Quad::maxNums;
		for (int32_t base = 0; base < quadCount; base += xx::Shader_Quad::maxNums) {
			int32_t n = std::min(xx::Shader_Quad::maxNums, quadCount - base);
			auto* dst = q.Alloc(tex, n);
			if (n >= xx::Shader_Quad::cParallelThreshold) {
				enki::TaskSet task(static_cast<uint32_t>(n), [&](enki::TaskSetPartition range, uint32_t) {
					for (uint32_t k = range.start; k < range.end; ++k) {
						dst[k].Fill(uv, positions[base + int32_t(k)], quadScale, 0.f, xx::RGBA8_White);
					}
				});
				scheduler.AddTaskSetToPipe(&task);
				scheduler.WaitforTask(&task);
			} else {
				for (int32_t k = 0; k < n; ++k) {
					dst[k].Fill(uv, positions[base + k], quadScale, 0.f, xx::RGBA8_White);
				}
			}
			q.Commit();
		}
	}
	else {
		// 256tex multi-threaded parallel fill of mapped data + texIndices chunks
		cachedBindless.resize(cTexCount);
		for (int32_t t = 0; t < cTexCount; ++t) {
			auto* tex = textures[t].pointer;
			if (tex->bindlessPage != q.bindlessPageId || !q.bindlessPageId) {
				if (!xx::DX12CanReserveBindless(1)) {
					q.Commit();
					xx::DX12BeginBindlessBatch(1);
					q.bindlessPageId = xx::DX12GetBindlessPageId();
				}
				tex->bindless = xx::DX12RegisterBindlessTexture(*tex);
				tex->bindlessPage = q.bindlessPageId;
			}
			cachedBindless[t] = tex->bindless;
		}
		q.batchCap = xx::Shader_Quad::maxNums;
		for (int32_t base = 0; base < quadCount; base += xx::Shader_Quad::maxNums) {
			int32_t n = std::min(xx::Shader_Quad::maxNums, quadCount - base);
			auto* dst = static_cast<xx::Shader_QuadData*>(q.pipeline.MapInstances(static_cast<UINT>(n)));
			auto* tdst = static_cast<xx::Shader_QuadMeta*>(q.pipeline.MapBufferData(0, static_cast<UINT>(n * sizeof(xx::Shader_QuadMeta))));
			q.count = n;
			if (n >= xx::Shader_Quad::cParallelThreshold) {
				enki::TaskSet task(static_cast<uint32_t>(n), [&](enki::TaskSetPartition range, uint32_t) {
					for (uint32_t k = range.start; k < range.end; ++k) {
						int32_t idx = base + int32_t(k);
						dst[k].Fill(uv, positions[idx], quadScale, 0.f, xx::RGBA8_White);
						auto b = cachedBindless[idx & (cTexCount - 1)];
						tdst[k] = { xx::Shader_QuadMeta::PackTex(b.srv, b.sampler), xx::Shader_QuadMeta::PackExtra(0, xx::QuadAnchorMode::Center) };
					}
				});
				scheduler.AddTaskSetToPipe(&task);
				scheduler.WaitforTask(&task);
			} else {
				for (int32_t k = 0; k < n; ++k) {
					int32_t idx = base + k;
					dst[k].Fill(uv, positions[idx], quadScale, 0.f, xx::RGBA8_White);
					auto b = cachedBindless[idx & (cTexCount - 1)];
					tdst[k] = { xx::Shader_QuadMeta::PackTex(b.srv, b.sampler), xx::Shader_QuadMeta::PackExtra(0, xx::QuadAnchorMode::Center) };
				}
			}
			q.Commit();
		}
	}
	gg.ShaderEnd();
	auto t1 = std::chrono::steady_clock::now();
	double submitMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

	if (frameInPhase >= warmupFrames) {
		stats[phase].submitMs.push_back(submitMs);
		stats[phase].frameMs.push_back(frameMs);
	}
	if (++frameInPhase >= warmupFrames + measureFrames) {
		stats[phase].Print();
		frameInPhase = 0;
		hasLastFrame = false;
		if (++phase >= phaseCount) {
			gg.running = false;
		}
	}
}
