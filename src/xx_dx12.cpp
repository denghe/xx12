#include "xx_dx12.h"
#include "xx_gamebase.h"
#include "xx_zstd.h"
#include "shaders/pack.h"
#include "shaders/compositor.vs.h"
#include "shaders/compositor.ps.h"
#include "shaders/mipmap.ps.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <format>
#include <mutex>
#include <random>
#include <thread>
#include <vector>
#include <d3d12sdklayers.h>
#include <wincodec.h>

namespace xx {
    struct DX12Resource {
        Microsoft::WRL::ComPtr<ID3D12Resource> object;
        D3D12_RESOURCE_DESC desc{};
        D3D12_RESOURCE_STATES state{};
        UINT64 submission{};
        UINT64 descriptorPage{};
        DXGI_FORMAT viewFormat{};
        D3D12_GPU_DESCRIPTOR_HANDLE srv{};
    };

namespace {
    std::string lastDx12InitError;

    void SetDx12InitError(std::string message) {
        lastDx12InitError = std::move(message);
    }

    std::string AdapterName(DXGI_ADAPTER_DESC1 const& desc) {
        int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, desc.Description, -1,
            nullptr, 0, nullptr, nullptr);
        if (length <= 1) return std::format("vendor 0x{:04X}, device 0x{:04X}", desc.VendorId, desc.DeviceId);
        std::string result(static_cast<size_t>(length), '\0');
        WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, desc.Description, -1,
            result.data(), length, nullptr, nullptr);
        result.resize(static_cast<size_t>(length - 1));
        return result;
    }

    using Microsoft::WRL::ComPtr;
    constexpr UINT frameCount = 3;
    constexpr UINT textureCount = 16;
    constexpr UINT constantCount = 14;

    void DumpDxHistory();

    void CheckDX(HRESULT hr, char const* operation) {
        if (FAILED(hr)) {
            if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_HUNG
                || hr == DXGI_ERROR_DEVICE_RESET)
                DumpDxHistory();
            XX_THROW(std::format("{} failed (HRESULT 0x{:08x})", operation, UINT(hr)));
        }
    }

    struct UploadPage {
        ComPtr<ID3D12Resource> buffer;
        uint8_t* mapped{};
        UINT64 capacity{}, used{}, submission{};
    };
    struct Slice {
        std::shared_ptr<UploadPage> page;
        UINT64 offset{};
        UINT size{};
        uint8_t* Data() const { return page->mapped + offset; }
        D3D12_GPU_VIRTUAL_ADDRESS Address() const { return page->buffer->GetGPUVirtualAddress() + offset; }
    };

    struct DescriptorPage {
        static constexpr UINT capacity = 8192;
        ComPtr<ID3D12DescriptorHeap> views, samplers;
        UINT used{};
        UINT64 id{};
        std::vector<D3D12_SAMPLER_DESC> samplerCache;
    };

    struct FrameSlot {
        ComPtr<ID3D12CommandAllocator> allocator;
        UINT64 fence{};
        std::vector<ComPtr<IUnknown>> keep;
        std::vector<std::shared_ptr<UploadPage>> pages, borrowed;
        std::vector<DescriptorPage> descriptors;
        size_t activeHeap{};
    };

    struct TextureBinding {
        DX12Texture texture;
        D3D12_SAMPLER_DESC sampler{};
        DXGI_FORMAT format{};
    };

    struct GraphicsState {
        D3D12_RENDER_TARGET_BLEND_DESC blend{};
        D3D12_CULL_MODE cull{ D3D12_CULL_MODE_NONE };
        bool frontCCW{}, multisample{}, depth{}, depthWrite{};
        D3D12_COMPARISON_FUNC comparison{ D3D12_COMPARISON_FUNC_LESS };
        DXGI_FORMAT format{}, depthFormat{};
        UINT samples{};
        D3D12_PRIMITIVE_TOPOLOGY_TYPE type{};

        bool operator==(GraphicsState const& other) const {
            return !memcmp(&blend, &other.blend, sizeof(blend)) && cull == other.cull
                && frontCCW == other.frontCCW && multisample == other.multisample && depth == other.depth
                && depthWrite == other.depthWrite && comparison == other.comparison && format == other.format
                && depthFormat == other.depthFormat && samples == other.samples && type == other.type;
        }
    };

    // Some AMD drivers have a small number of DxcCache slots per executable.
    // Set the process environment before the first AMD device creation, including retries.
    struct AmdShaderCache {
        static constexpr auto variable = L"AMD_SHADER_DISK_CACHE_PATH";
        HANDLE lock{ INVALID_HANDLE_VALUE };
        std::filesystem::path path;

        // The driver can keep .parc files open past DX12Shutdown. Reuse idle
        // directories instead of deleting them or accumulating one per launch.
        bool TryAcquire(std::filesystem::path dir, DWORD creation) {
            auto handle = CreateFileW((dir / L"xx12.lock").c_str(), GENERIC_WRITE, 0, nullptr,
                creation, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (handle == INVALID_HANDLE_VALUE) return false;
            if (!SetEnvironmentVariableW(variable, dir.c_str())) {
                auto error = GetLastError();
                CloseHandle(handle);
                throw std::system_error(int(error), std::system_category(), "SetEnvironmentVariableW");
            }
            lock = handle;
            path = std::move(dir);
            return true;
        }

        void Init() {
            if (lock != INVALID_HANDLE_VALUE || GetEnvironmentVariableW(variable, nullptr, 0)) return;
            // AMD_SHADER_DISK_CACHE_PATH only exists in the native Windows AMD driver. Under
            // Wine/Proton (e.g. Steam Deck) vkd3d-proton owns shader caching, so leave the
            // prefix alone instead of creating per-instance cache directories there.
            if (auto nt = GetModuleHandleW(L"ntdll.dll"); nt && GetProcAddress(nt, "wine_get_version")) return;
            try {
                std::wstring buf(32768, L'\0');
                auto n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
                if (!n || n >= buf.size()) {
                    XX_LOG_WARN("Cannot determine executable name for AMD shader cache");
                    return;
                }
                auto prefix = std::filesystem::path(std::wstring_view(buf.data(), n)).stem().wstring() + L"-amd-cache-";
                n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf.data(), DWORD(buf.size()));
                auto root = n && n < buf.size() ? std::filesystem::path(std::wstring_view(buf.data(), n))
                                                : std::filesystem::temp_directory_path();
                root /= L"xx12";
                std::filesystem::create_directories(root);
                for (auto const& entry : std::filesystem::directory_iterator(root)) {
                    auto name = entry.path().filename().wstring();
                    if (name.size() == prefix.size() + 16 && name.starts_with(prefix)
                        && TryAcquire(entry.path(), OPEN_EXISTING)) return;
                }
                std::random_device random;
                auto dir = root / std::format(L"{}{:08x}{:08x}", prefix, random(), random());
                if (!std::filesystem::create_directory(dir) || !TryAcquire(dir, CREATE_NEW))
                    XX_LOG_WARN("Cannot reserve an isolated AMD shader cache directory");
            } catch (std::exception const& e) {
                XX_LOG_WARN(std::format("Cannot isolate AMD shader cache: {}", e.what()));
            }
        }

        ~AmdShaderCache() {
            if (lock == INVALID_HANDLE_VALUE) return;
            wchar_t current[32768];
            auto n = GetEnvironmentVariableW(variable, current, DWORD(std::size(current)));
            if (n && n < std::size(current) && path.native() == current)
                SetEnvironmentVariableW(variable, nullptr);
            CloseHandle(lock);
        }
    };

    struct DX12State {
        AmdShaderCache amdCache; // Destroy after releasing the DX12 objects.
        ComPtr<ID3D12Device> device;
        ComPtr<ID3D12InfoQueue> diagnostics;
        ComPtr<IDXGIFactory4> factory;
        ComPtr<IDXGIAdapter1> adapter;
        D3D_FEATURE_LEVEL level{};
        ComPtr<ID3D12CommandQueue> queue;
        ComPtr<ID3D12GraphicsCommandList> list;
        ComPtr<ID3D12Fence> fence;
        HANDLE event{};
        UINT64 serial{ 1 }, heapId{};
        FrameSlot slots[frameCount];
        FrameSlot* slot{};
        UINT viewStep{}, samplerStep{};
        ComPtr<ID3D12DescriptorHeap> rtv, dsv;
        ComPtr<ID3D12RootSignature> computeRoot;
        ComPtr<ID3D12CommandSignature> dispatchSignature;
        ComPtr<ID3D12CommandSignature> drawSignature;
        ComPtr<IDXGISwapChain1> swapChain;
        ComPtr<IDXGISwapChain3> swapChain3;
        DX12Texture output[frameCount], scene, target;
        // Most recently used first. Multipass scenes alternate between several target sizes.
        std::array<DX12Texture, 4> depthTargets;
        DX12Pipeline compositor, mipmap;
        D3D12_SAMPLER_DESC compositorSampler{};
        std::array<TextureBinding, textureCount> textures;
        bool traceDraws{};
        bool offscreen{};
        decltype(DX12OutputConfig::onDeviceDiagnostic) onDeviceDiagnostic{};
        std::array<std::string, 64> drawHistory;
        uint64_t drawHistoryCount{};
        GraphicsState graphics;
        D3D12_RECT rect{};
        D3D12_VIEWPORT viewport{};
        bool scissorEnabled{}, targetDirty{ true };
        HWND hwnd{};
        int backBufferWidth{}, backBufferHeight{};
        bool hdrActive{}, hdrAvailable{}, vsync{}, tearingSupported{}, outputDirty{};
        float maxFrameRate{};
        double frameInterval{};
        double startupDelay{};
        bool startupPaced{};
        std::chrono::steady_clock::time_point nextFrame{};
        ULONGLONG nextOutputCheck{};
        HMONITOR currentMonitor{};
        float paperWhiteNits{ 203.f };
        RGBA8 clearColor{};
        DX12OutputMode requestedMode{};
        DXGI_FORMAT format{};
        DXGI_COLOR_SPACE_TYPE colorSpace{};
        std::string outputStatus{ "SDR" };

        static constexpr uint32_t cReadbackSlots = 4;
        struct ReadbackSlot {
            enum State : uint8_t { Free, Queued, InFlight, InUse };
            ComPtr<ID3D12Resource> buffer;
            UINT64 capacity{};
            UINT64 fence{};
            UINT64 totalBytes{};
            UINT width{}, height{}, rowPitch{};
            bool hdr{};
            float paperWhiteNits{ 203.f };
            State state{ Free };
        };
        std::array<ReadbackSlot, cReadbackSlots> readbackPool{};
        std::mutex readbackMutex;

        ~DX12State() {
            if (event) CloseHandle(event);
        }
    };
    // GameBase may be a global in another translation unit. Its destructor owns shutdown.
    DX12State* dx{};

    void AppendDredReport(std::string& report) {
        ComPtr<ID3D12DeviceRemovedExtendedData> dred;
        if (FAILED(dx->device.As(&dred))) return;
        D3D12_DRED_PAGE_FAULT_OUTPUT fault{};
        if (SUCCEEDED(dred->GetPageFaultAllocationOutput(&fault))) {
            report += std::format("\nDRED faultVA=0x{:X}", fault.PageFaultVA);
            auto allocations = [&](D3D12_DRED_ALLOCATION_NODE const* node, char const* kind) {
                for (int i = 0; node && i < 16; node = node->pNext, ++i) {
                    report += std::format("\nDRED {} type={} name={}", kind, int(node->AllocationType),
                        node->ObjectNameA ? node->ObjectNameA : "unnamed");
                }
            };
            allocations(fault.pHeadExistingAllocationNode, "existing");
            allocations(fault.pHeadRecentFreedAllocationNode, "freed");
        }
        D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT history{};
        if (FAILED(dred->GetAutoBreadcrumbsOutput(&history))) return;
        for (auto node = history.pHeadAutoBreadcrumbNode; node; node = node->pNext) {
            if (!node->pLastBreadcrumbValue || !node->pCommandHistory) continue;
            auto done = *node->pLastBreadcrumbValue;
            report += std::format("\nDRED completed={}/{} nextOp={}", done, node->BreadcrumbCount,
                done < node->BreadcrumbCount ? int(node->pCommandHistory[done]) : -1);
        }
    }

    void DumpDxHistory() {
        if (!dx || !dx->drawHistoryCount) return;
        auto first = dx->drawHistoryCount > dx->drawHistory.size()
            ? dx->drawHistoryCount - dx->drawHistory.size() : 0;
        for (uint64_t n = first; n < dx->drawHistoryCount; ++n) {
            auto const& line = dx->drawHistory[n % dx->drawHistory.size()];
            if (!line.empty()) XX_LOG_ERROR(line);
        }
    }

    void RecordDxDraw(UINT vertices, UINT instances, bool indexed, bool usesHeap, uint64_t pageId) {
        if (!dx) return;
        auto index = dx->drawHistoryCount++ % dx->drawHistory.size();
        dx->drawHistory[index] = std::format("DX12 draw serial={} ordinal={} {} vertices={} instances={} heap={} page={}",
            dx->serial, dx->drawHistoryCount, indexed ? "indexed" : "instanced", vertices, instances,
            usesHeap ? 1 : 0, pageId);
    }

    UINT64 Completed() {
        auto done = dx->fence->GetCompletedValue();
        if (done == UINT64_MAX) CheckDX(dx->device->GetDeviceRemovedReason(), "DX12 device removed");
        return done;
    }

    void CheckDiagnostics() {
        if (!dx->diagnostics) return;
        auto queue = dx->diagnostics.Get();
        bool failed{};
        for (UINT64 i = 0; i < queue->GetNumStoredMessages(); ++i) {
            SIZE_T size{};
            queue->GetMessage(i, nullptr, &size);
            std::vector<uint8_t> data(size);
            auto message = reinterpret_cast<D3D12_MESSAGE*>(data.data());
            if (SUCCEEDED(queue->GetMessage(i, message, &size)) && message->Severity <= D3D12_MESSAGE_SEVERITY_WARNING) {
                std::fprintf(stderr, "DX12 [%u] %s\n", UINT(message->ID), message->pDescription);
                failed |= message->Severity <= D3D12_MESSAGE_SEVERITY_ERROR;
            }
        }
        queue->ClearStoredMessages();
        if (failed) XX_THROW("DX12 validation failed");
    }

    void PaceFrame() {
        if (!dx->frameInterval && !dx->startupDelay) return;
        auto now = std::chrono::steady_clock::now();
        if (!dx->startupPaced) {
            dx->startupPaced = true;
            if (dx->startupDelay > 0) {
                std::this_thread::sleep_for(std::chrono::duration<double>(dx->startupDelay));
                now = std::chrono::steady_clock::now();
            }
        }
        if (!dx->frameInterval) return;
        if (dx->nextFrame.time_since_epoch().count() == 0) {
            dx->nextFrame = now;
        } else if (now < dx->nextFrame) {
            std::this_thread::sleep_until(dx->nextFrame);
        }
        auto scheduled = dx->nextFrame.time_since_epoch().count() == 0 ? now : dx->nextFrame;
        dx->nextFrame = scheduled + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(dx->frameInterval));
        // A debugger stop or a long shader compile must not cause an
        // unbounded catch-up burst that recreates the multi-process queue
        // flood.  Restart the pacing clock after a missed interval.
        auto after = std::chrono::steady_clock::now();
        if (after > dx->nextFrame + std::chrono::duration<double>(dx->frameInterval * 4.0))
            dx->nextFrame = after;
    }

    void WaitFor(UINT64 value) {
        if (Completed() >= value) return;
        CheckDX(dx->fence->SetEventOnCompletion(value, dx->event), "SetEventOnCompletion");
        if (WaitForSingleObject(dx->event, INFINITE) != WAIT_OBJECT_0 || Completed() < value)
            XX_THROW("DX12 fence wait failed");
    }

    // Start lazily: don't block the CPU on a busy slot until it needs to record work.
    ID3D12GraphicsCommandList* Commands() {
        if (!dx->slot) {
            auto& slot = dx->slots[(dx->serial - 1) % frameCount];
            WaitFor(slot.fence);
            slot.keep.clear();
            slot.borrowed.clear();
            // A page can be referenced by a persistent stream (for example the
            // quad corner buffer) after the slot that allocated it has retired.
            // Resetting such a page here lets a later upload overwrite bytes that
            // an in-flight command list still reads.  Only pages owned solely by
            // this slot may be recycled.  Persistent pages remain append-only and
            // a new page is allocated when they run out of space.
            std::erase_if(slot.pages, [](auto const& page) {
                return page.use_count() != 1 || dx->serial - page->submission > 60;
            });
            auto completed = dx->fence->GetCompletedValue();
            for (auto& page : slot.pages) {
                if (page.use_count() == 1 && page->submission <= completed) {
                    page->used = 0;
                    page->submission = 0;
                }
            }
            for (auto& heap : slot.descriptors) heap.id = 0;
            slot.activeHeap = 0;
            CheckDX(slot.allocator->Reset(), "Reset command allocator");
            CheckDX(dx->list->Reset(slot.allocator.Get(), nullptr), "Reset command list");
            dx->slot = &slot;
            dx->targetDirty = true;
        }
        return dx->list.Get();
    }

    std::array<float, 4> ClearValues(RGBA8 c) {
        return { c.r / 255.f, c.g / 255.f, c.b / 255.f, c.a / 255.f };
    }

    ComPtr<ID3D12Resource> Allocate(D3D12_RESOURCE_DESC const& desc, D3D12_HEAP_TYPE type,
        D3D12_RESOURCE_STATES initial, RGBA8 clearColor = {}) {
        D3D12_HEAP_PROPERTIES props{};
        props.Type = type;
        props.CreationNodeMask = props.VisibleNodeMask = 1;
        ComPtr<ID3D12Resource> result;
        D3D12_CLEAR_VALUE clear{ desc.Format };
        if (desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL) clear.DepthStencil.Depth = 1.f;
        if (desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET) std::ranges::copy(ClearValues(clearColor), clear.Color);
        bool clearable = desc.Flags & (D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL | D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
        CheckDX(dx->device->CreateCommittedResource(&props, D3D12_HEAP_FLAG_NONE, &desc, initial,
            clearable ? &clear : nullptr, IID_PPV_ARGS(&result)), "CreateCommittedResource");
        return result;
    }

    D3D12_RESOURCE_DESC BufferDesc(UINT64 bytes) {
        D3D12_RESOURCE_DESC d{};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = bytes;
        d.Height = d.DepthOrArraySize = d.MipLevels = d.SampleDesc.Count = 1;
        d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        return d;
    }

    Slice ReserveUpload(UINT bytes, UINT alignment = 16) {
        Commands();
        auto& pages = dx->slot->pages;
        for (auto& page : pages) {
            auto offset = (page->used + alignment - 1) & ~UINT64(alignment - 1);
            if (offset + bytes > page->capacity) continue;
            page->used = offset + bytes;
            page->submission = dx->serial;
            return { page, offset, bytes };
        }
        auto page = std::make_shared<UploadPage>();
        page->capacity = std::max<UINT64>(1024 * 1024, (UINT64(bytes) + 65535) & ~UINT64(65535));
        page->buffer = Allocate(BufferDesc(page->capacity), D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
        D3D12_RANGE noRead{};
        CheckDX(page->buffer->Map(0, &noRead, reinterpret_cast<void**>(&page->mapped)), "Map upload page");
        page->used = bytes;
        page->submission = dx->serial;
        pages.push_back(page);
        return { page, 0, bytes };
    }

    D3D12_GPU_VIRTUAL_ADDRESS UseSlice(Slice const& slice) {
        if (slice.page->submission != dx->serial) {
            dx->slot->borrowed.push_back(slice.page);
            slice.page->submission = dx->serial;
        }
        return slice.Address();
    }

    ID3D12Resource* UseResource(DX12Resource& resource, D3D12_RESOURCE_STATES state) {
        auto list = Commands();
        auto object = resource.object.Get();
        if (resource.submission != dx->serial) {
            // Buffers decay to COMMON at ExecuteCommandLists boundaries. Textures
            // use explicit transitions and retain their state across submissions.
            if (resource.desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER)
                resource.state = D3D12_RESOURCE_STATE_COMMON;
            dx->slot->keep.emplace_back(object);
            resource.submission = dx->serial;
        }
        D3D12_RESOURCE_BARRIER barrier{};
        if (resource.state != state) {
            // D3D12 implicitly promotes buffers from COMMON on vertex fetch.
            // Track the promoted state for later writes in this submission.
            // In particular, COPY_DEST -> vertex still needs a real barrier.
            if (resource.desc.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER
                && resource.state == D3D12_RESOURCE_STATE_COMMON
                && state == D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER) {
                resource.state = state;
                return object;
            }
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition = { object, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, resource.state, state };
            resource.state = state;
        } else if (state == D3D12_RESOURCE_STATE_UNORDERED_ACCESS) {
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
            barrier.UAV.pResource = object;
        } else return object;
        list->ResourceBarrier(1, &barrier);
        return object;
    }

    ComPtr<ID3D12DescriptorHeap> MakeHeap(D3D12_DESCRIPTOR_HEAP_TYPE type, UINT count, bool visible) {
        D3D12_DESCRIPTOR_HEAP_DESC desc{ type, count, visible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE
            : D3D12_DESCRIPTOR_HEAP_FLAG_NONE };
        ComPtr<ID3D12DescriptorHeap> heap;
        CheckDX(dx->device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&heap)), "CreateDescriptorHeap");
        return heap;
    }

    void Execute() {
        CheckDX(dx->list->Close(), "Close command list");
        ID3D12CommandList* lists[]{ dx->list.Get() };
        dx->queue->ExecuteCommandLists(1, lists);
    }

    void Retire() {
        CheckDX(dx->queue->Signal(dx->fence.Get(), dx->serial), "Signal frame fence");
        dx->slot->fence = dx->serial++;
        dx->slot = nullptr;
        CheckDiagnostics();
    }
}

void DX12Submit() {
    if (!dx || !dx->slot) return;
    Execute();
    Retire();
}

void DX12WaitIdle() {
    if (!dx || !dx->fence) return;
    DX12Submit();
    WaitFor(dx->serial - 1);
    CheckDiagnostics();
}

namespace {
    D3D12_BLEND ToBlendFactor(BlendFactor value) {
        switch (value) {
        case BlendFactor::Zero: return D3D12_BLEND_ZERO;
        case BlendFactor::One: return D3D12_BLEND_ONE;
        case BlendFactor::SrcAlpha: return D3D12_BLEND_SRC_ALPHA;
        case BlendFactor::OneMinusSrcAlpha: return D3D12_BLEND_INV_SRC_ALPHA;
        case BlendFactor::DstAlpha: return D3D12_BLEND_DEST_ALPHA;
        case BlendFactor::OneMinusDstAlpha: return D3D12_BLEND_INV_DEST_ALPHA;
        case BlendFactor::DstColor: return D3D12_BLEND_DEST_COLOR;
        case BlendFactor::OneMinusDstColor: return D3D12_BLEND_INV_DEST_COLOR;
        case BlendFactor::SrcColor: return D3D12_BLEND_SRC_COLOR;
        case BlendFactor::OneMinusSrcColor: return D3D12_BLEND_INV_SRC_COLOR;
        case BlendFactor::SrcAlphaSaturate: return D3D12_BLEND_SRC_ALPHA_SAT;
        default: XX_THROW(std::format("Unsupported blend factor: {}", static_cast<uint8_t>(value)));
        }
    }

    D3D12_BLEND_OP ToBlendOp(BlendOp value) {
        switch (value) {
        case BlendOp::Add: return D3D12_BLEND_OP_ADD;
        case BlendOp::Subtract: return D3D12_BLEND_OP_SUBTRACT;
        case BlendOp::ReverseSubtract: return D3D12_BLEND_OP_REV_SUBTRACT;
        case BlendOp::Min: return D3D12_BLEND_OP_MIN;
        case BlendOp::Max: return D3D12_BLEND_OP_MAX;
        default: XX_THROW(std::format("Unsupported blend operation: {}", static_cast<uint8_t>(value)));
        }
    }

    void ReadRows(ID3D12Resource* buffer, void* dst, UINT pitch, UINT srcPitch, UINT bytes, UINT rows) {
        D3D12_RANGE range{ 0, size_t(rows - 1) * srcPitch + bytes };
        void* mapped{};
        CheckDX(buffer->Map(0, &range, &mapped), "Map readback");
        for (UINT i = 0; i < rows; ++i)
            memcpy(static_cast<uint8_t*>(dst) + size_t(i) * pitch,
                static_cast<uint8_t*>(mapped) + size_t(i) * srcPitch, bytes);
        D3D12_RANGE noWrite{};
        buffer->Unmap(0, &noWrite);
    }

    D3D12_TEXTURE_COPY_LOCATION TextureFootprint(D3D12_RESOURCE_DESC desc, UINT pitch, UINT& bytes, UINT& rows, UINT mipLevel = 0) {
        D3D12_TEXTURE_COPY_LOCATION location{};
        location.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
        UINT64 rowSize{}, size{};
        // BC textures have one copy row per block row, not per pixel row.
        dx->device->GetCopyableFootprints(&desc, mipLevel, 1, 0, &location.PlacedFootprint, &rows, &rowSize, &size);
        if (desc.SampleDesc.Count != 1 || pitch < rowSize || !rowSize || !rows || size > UINT_MAX)
            XX_THROW("Invalid DX12 texture copy layout");
        bytes = UINT(rowSize);
        return location;
    }

    D3D12_CPU_DESCRIPTOR_HANDLE TargetView(DX12Texture const& texture) {
        if (!texture || !(texture.resource->desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET))
            XX_THROW("Missing render target");
        auto target = UseResource(*texture.resource, D3D12_RESOURCE_STATE_RENDER_TARGET);
        // RTV/DSV descriptors are copied by the command list at record time.
        auto view = dx->rtv->GetCPUDescriptorHandleForHeapStart();
        dx->device->CreateRenderTargetView(target, nullptr, view);
        return view;
    }

    void BindTarget() {
        auto list = Commands();
        if (!dx->targetDirty && dx->target.resource->state == D3D12_RESOURCE_STATE_RENDER_TARGET) return;
        auto rtv = TargetView(dx->target);
        auto dsv = dx->dsv->GetCPUDescriptorHandleForHeapStart();
        if (dx->graphics.depth) UseResource(*dx->depthTargets.front().resource, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        list->OMSetRenderTargets(1, &rtv, FALSE, dx->graphics.depth ? &dsv : nullptr);
        list->RSSetViewports(1, &dx->viewport);
        auto& d = dx->target.resource->desc;
        D3D12_RECT full{ 0, 0, LONG(d.Width), LONG(d.Height) };
        list->RSSetScissorRects(1, dx->scissorEnabled ? &dx->rect : &full);
        dx->targetDirty = false;
    }

    void CheckBuffer(DX12Buffer const& buffer, UINT bytes, UINT offset) {
        if (!buffer || !bytes || UINT64(offset) + bytes > buffer.resource->desc.Width)
            XX_THROW("Invalid DX12 buffer range");
    }
}

void DX12Texture::Init(UINT width, UINT height, DXGI_FORMAT format, bool renderTarget, UINT samples, RGBA8 clearColor, UINT mipLevels) {
    if (!DX12GetDevice() || !width || !height || !samples) XX_THROW("Invalid DX12 texture creation");
    auto next = std::make_shared<DX12Resource>();
    auto& d = next->desc;
    d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width = width;
    d.Height = height;
    d.MipLevels = static_cast<UINT16>(std::max(1u, mipLevels));
    d.DepthOrArraySize = 1;
    d.Format = format;
    d.SampleDesc.Count = samples;
    if (format == DXGI_FORMAT_D32_FLOAT || format == DXGI_FORMAT_D24_UNORM_S8_UINT) {
        d.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        next->state = D3D12_RESOURCE_STATE_DEPTH_WRITE;
    } else if (renderTarget) {
        d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        next->state = D3D12_RESOURCE_STATE_RENDER_TARGET;
    } else next->state = D3D12_RESOURCE_STATE_COPY_DEST;
    next->object = Allocate(d, D3D12_HEAP_TYPE_DEFAULT, next->state, clearColor);
    resource = std::move(next);
}

D3D12_RESOURCE_DESC DX12Texture::GetDesc() const { return resource ? resource->desc : D3D12_RESOURCE_DESC{}; }

void DX12Texture::Upload(void const* data, UINT pitch, UINT mipLevel) {
    if (!resource || !data || mipLevel >= resource->desc.MipLevels) XX_THROW("Invalid texture upload");
    UINT bytes{}, rows{};
    auto src = TextureFootprint(resource->desc, pitch, bytes, rows, mipLevel);
    auto stride = src.PlacedFootprint.Footprint.RowPitch;
    auto slice = ReserveUpload(stride * (rows - 1) + bytes, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT);
    for (UINT i = 0; i < rows; ++i)
        memcpy(slice.Data() + size_t(i) * stride, static_cast<uint8_t const*>(data) + size_t(i) * pitch, bytes);
    src.pResource = slice.page->buffer.Get();
    src.PlacedFootprint.Offset = slice.offset;
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = UseResource(*resource, D3D12_RESOURCE_STATE_COPY_DEST);
    dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    dst.SubresourceIndex = mipLevel;
    Commands()->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
}

void DX12Texture::Read(void* data, UINT pitch, UINT x, UINT y, UINT width, UINT height, UINT mipLevel) const {
    auto desc = GetDesc();
    if (mipLevel >= desc.MipLevels) XX_THROW("Invalid texture readback mip");
    desc.Width = std::max<UINT64>(1, desc.Width >> mipLevel);
    desc.Height = std::max(1u, desc.Height >> mipLevel);
    desc.MipLevels = 1;
    if (!data || !width || !height || UINT64(x) + width > desc.Width || UINT64(y) + height > desc.Height)
        XX_THROW("Invalid texture readback bounds");
    desc.Width = width;
    desc.Height = height;
    UINT bytes{}, rows{};
    auto dst = TextureFootprint(desc, pitch, bytes, rows);
    auto stride = dst.PlacedFootprint.Footprint.RowPitch;
    auto read = Allocate(BufferDesc(UINT64(stride) * rows), D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
    dst.pResource = read.Get();
    auto previous = resource->state;
    D3D12_TEXTURE_COPY_LOCATION src{ UseResource(*resource, D3D12_RESOURCE_STATE_COPY_SOURCE) };
    src.SubresourceIndex = mipLevel;
    D3D12_BOX box{ x, y, 0, x + width, y + height, 1 };
    Commands()->CopyTextureRegion(&dst, 0, 0, 0, &src, &box);
    UseResource(*resource, previous);
    DX12WaitIdle();
    ReadRows(read.Get(), data, pitch, stride, bytes, rows);
}

void DX12Resolve(DX12Texture const& dst, DX12Texture const& src) {
    auto d = dst.GetDesc(), s = src.GetDesc();
    if (!dst || !src || d.SampleDesc.Count != 1 || s.SampleDesc.Count <= 1 || d.Format != s.Format
        || d.Width != s.Width || d.Height != s.Height) XX_THROW("Incompatible MSAA resolve");
    auto from = UseResource(*src.resource, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
    auto to = UseResource(*dst.resource, D3D12_RESOURCE_STATE_RESOLVE_DEST);
    Commands()->ResolveSubresource(to, 0, from, 0, d.Format);
}

void DX12Buffer::Init(UINT bytes, bool allowUAV) {
    if (!DX12GetDevice() || !bytes) XX_THROW("Invalid DX12 buffer creation");
    auto next = std::make_shared<DX12Resource>();
    next->desc = BufferDesc(bytes);
    if (allowUAV) next->desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    next->object = Allocate(next->desc, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COMMON);
    resource = std::move(next);
}

void DX12Buffer::Upload(void const* data, UINT bytes, UINT offset) {
    CheckBuffer(*this, bytes, offset);
    if (!data) XX_THROW("Missing buffer data");
    auto slice = ReserveUpload(bytes);
    memcpy(slice.Data(), data, bytes);
    auto dst = UseResource(*resource, D3D12_RESOURCE_STATE_COPY_DEST);
    Commands()->CopyBufferRegion(dst, offset, slice.page->buffer.Get(), slice.offset, bytes);
}

void DX12Buffer::Read(void* data, UINT bytes, UINT offset) const {
    CheckBuffer(*this, bytes, offset);
    if (!data) XX_THROW("Missing readback destination");
    auto read = Allocate(BufferDesc(bytes), D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
    auto src = UseResource(*resource, D3D12_RESOURCE_STATE_COPY_SOURCE);
    Commands()->CopyBufferRegion(read.Get(), 0, src, offset, bytes);
    DX12WaitIdle();
    ReadRows(read.Get(), data, bytes, bytes, bytes, 1);
}

void DX12BufferReadback::Copy(DX12Buffer const& source, UINT bytes, UINT offset) {
    CheckBuffer(source, bytes, offset);
    if (pending) XX_THROW("DX12 buffer readback already pending");
    if (size != bytes) {
        buffer = Allocate(BufferDesc(bytes), D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
        size = bytes;
    }
    auto src = UseResource(*source.resource, D3D12_RESOURCE_STATE_COPY_SOURCE);
    Commands()->CopyBufferRegion(buffer.Get(), 0, src, offset, bytes);
    dx->slot->keep.emplace_back(buffer.Get());
    pending = dx->serial;
}

bool DX12BufferReadback::TryRead(void* dst, UINT bytes) {
    if (!pending || Completed() < pending) return false;
    if (!dst || size != bytes) XX_THROW("Invalid DX12 readback destination");
    ReadRows(buffer.Get(), dst, bytes, bytes, bytes, 1);
    pending = 0;
    return true;
}

void DX12Buffer::CopyFrom(DX12Buffer const& src, UINT bytes, UINT dstOffset, UINT srcOffset) {
    CheckBuffer(*this, bytes, dstOffset);
    CheckBuffer(src, bytes, srcOffset);
    if (src.resource == resource) XX_THROW("Cannot copy a buffer into itself");
    auto from = UseResource(*src.resource, D3D12_RESOURCE_STATE_COPY_SOURCE);
    auto to = UseResource(*resource, D3D12_RESOURCE_STATE_COPY_DEST);
    Commands()->CopyBufferRegion(to, dstOffset, from, srcOffset, bytes);
}

void DX12Viewport(D3D12_VIEWPORT const& viewport) {
    if (!dx) return;
    dx->viewport = viewport;
    dx->targetDirty = true;
}

void DX12Viewport(int width, int height, int x, int y) {
    if (width > 0 && height > 0) DX12Viewport({ float(x), float(y), float(width), float(height), 0, 1 });
}

void DX12SetScissorEnabled(bool enabled) {
    if (!dx) return;
    dx->scissorEnabled = enabled;
    dx->targetDirty = true;
}

bool DX12GetScissor(D3D12_RECT& rect, D3D12_VIEWPORT& viewport) {
    if (!dx) return false;
    rect = dx->rect;
    viewport = dx->viewport;
    return dx->scissorEnabled;
}

void DX12SetScissorRect(int x, int y, int width, int height) {
    if (!dx) return;
    dx->rect = { x, y, x + std::max(width, 0), y + std::max(height, 0) };
    dx->targetDirty = true;
}

void DX12ClearTarget(DX12Texture const& target, float const* color) {
    auto view = TargetView(target);
    Commands()->ClearRenderTargetView(view, color, 0, nullptr);
}

void DX12Clear(RGBA8 color) {
    if (!dx || !dx->target) return;
    DX12ClearTarget(dx->target, ClearValues(color).data());
}

void DX12BindRenderTarget(DX12Texture const& target) {
    auto d = target.GetDesc();
    if (!(d.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) XX_THROW("Texture has no render target");
    DX12UnbindShaderResources();
    dx->target = target;
    dx->graphics.format = d.Format;
    dx->graphics.samples = d.SampleDesc.Count;
    DX12DepthTestEnd();
    DX12SetScissorEnabled(false);
    DX12Viewport(int(d.Width), int(d.Height));
}

void DX12BindBackBuffer() { if (dx && dx->scene) DX12BindRenderTarget(dx->scene); }
DX12Texture DX12GetRenderTarget() { return dx ? dx->target : DX12Texture{}; }
DX12Texture DX12GetOutputTexture() {
    if (!dx || !dx->swapChain3) return {};
    return dx->output[dx->swapChain3->GetCurrentBackBufferIndex()];
}

void DX12GetRenderTargetSize(int& width, int& height) {
    auto d = DX12GetRenderTarget().GetDesc();
    width = int(d.Width);
    height = int(d.Height);
}

void DX12BindTexture(UINT slot, DX12Texture const& texture, D3D12_SAMPLER_DESC const& sampler, DXGI_FORMAT format) {
    if (!texture || slot >= textureCount || texture.resource == dx->target.resource)
        XX_THROW("Invalid texture binding or sampling from active target");
    dx->textures[slot] = { texture, sampler, format == DXGI_FORMAT_UNKNOWN ? texture.resource->desc.Format : format };
}

void DX12UnbindShaderResources() { dx->textures = {}; }

void DX12SetRasterizer(D3D12_CULL_MODE cull, bool frontCCW, bool multisample) {
    dx->graphics.cull = cull;
    dx->graphics.frontCCW = frontCCW;
    dx->graphics.multisample = multisample;
}

void DX12SetBlendDesc(D3D12_RENDER_TARGET_BLEND_DESC const& desc) { dx->graphics.blend = desc; }

static D3D12_RENDER_TARGET_BLEND_DESC MakeBlendDesc(BlendState const& state) {
    auto alpha = [](D3D12_BLEND factor) {
        switch (factor) {
        case D3D12_BLEND_SRC_COLOR: return D3D12_BLEND_SRC_ALPHA;
        case D3D12_BLEND_INV_SRC_COLOR: return D3D12_BLEND_INV_SRC_ALPHA;
        case D3D12_BLEND_DEST_COLOR: return D3D12_BLEND_DEST_ALPHA;
        case D3D12_BLEND_INV_DEST_COLOR: return D3D12_BLEND_INV_DEST_ALPHA;
        default: return factor;
        }
    };
    D3D12_RENDER_TARGET_BLEND_DESC desc{};
    desc.SrcBlend = ToBlendFactor(state.src);
    desc.DestBlend = ToBlendFactor(state.dst);
    desc.BlendOp = ToBlendOp(state.op);
    desc.BlendEnable = !(desc.SrcBlend == D3D12_BLEND_ONE && desc.DestBlend == D3D12_BLEND_ZERO
        && desc.BlendOp == D3D12_BLEND_OP_ADD);
    desc.SrcBlendAlpha = alpha(desc.SrcBlend);
    desc.DestBlendAlpha = alpha(desc.DestBlend);
    desc.BlendOpAlpha = desc.BlendOp;
    desc.LogicOp = D3D12_LOGIC_OP_NOOP;
    desc.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    return desc;
}

void DX12SetBlend(BlendState const& state) {
    if (dx) DX12SetBlendDesc(MakeBlendDesc(state));
}

bool DX12DepthTestSupported() {
    if (!DX12GetDevice()) return false;
    auto& format = dx->graphics.depthFormat;
    if (format != DXGI_FORMAT_UNKNOWN) return true;
    for (auto candidate : { DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_D24_UNORM_S8_UINT }) {
        D3D12_FEATURE_DATA_FORMAT_SUPPORT support{ candidate };
        if (SUCCEEDED(dx->device->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT, &support, sizeof(support)))
            && (support.Support1 & D3D12_FORMAT_SUPPORT1_DEPTH_STENCIL)) {
            format = candidate;
            return true;
        }
    }
    return false;
}

bool DX12DepthTestBegin(float clearDepth) {
    if (!DX12DepthTestSupported() || !dx->target) return false;
    auto const& target = dx->target.resource->desc;
    auto& depths = dx->depthTargets;
    auto match = std::find_if(depths.begin(), depths.end(), [&](DX12Texture const& texture) {
        if (!texture) return false;
        auto const& d = texture.resource->desc;
        return d.Width == target.Width && d.Height == target.Height && d.Format == dx->graphics.depthFormat
            && d.SampleDesc.Count == target.SampleDesc.Count;
    });
    auto dsv = dx->dsv->GetCPUDescriptorHandleForHeapStart();
    if (match != depths.begin()) {
        if (match == depths.end()) {
            // UseResource keeps evicted allocations alive until their submissions retire.
            match = depths.end() - 1;
            match->Init(UINT(target.Width), target.Height, dx->graphics.depthFormat, false, target.SampleDesc.Count);
        }
        std::rotate(depths.begin(), match, match + 1);
        dx->device->CreateDepthStencilView(depths.front().resource->object.Get(), nullptr, dsv);
    }
    UseResource(*depths.front().resource, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    Commands()->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, std::clamp(clearDepth, 0.f, 1.f), 0, 0, nullptr);
    DX12SetDepth(true, true);
    return true;
}

void DX12SetDepth(bool enabled, bool write, D3D12_COMPARISON_FUNC func) {
    dx->graphics.depth = enabled;
    dx->graphics.depthWrite = write;
    dx->graphics.comparison = func;
    dx->targetDirty = true;
}

void DX12DepthTestEnd() { DX12SetDepth(false, false); }

namespace {
    ComPtr<ID3D12RootSignature> RootSignature(std::vector<D3D12_ROOT_PARAMETER> const& params, bool graphics,
        D3D12_ROOT_SIGNATURE_FLAGS flags = D3D12_ROOT_SIGNATURE_FLAG_NONE) {
        D3D12_ROOT_SIGNATURE_DESC desc{};
        desc.NumParameters = UINT(params.size());
        desc.pParameters = params.data();
        desc.Flags = flags;
        if (graphics) desc.Flags |= D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
        ComPtr<ID3DBlob> code, errors;
        auto hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &code, &errors);
        if (FAILED(hr) && errors) XX_THROW(static_cast<char const*>(errors->GetBufferPointer()));
        CheckDX(hr, "Serialize root signature");
        ComPtr<ID3D12RootSignature> root;
        CheckDX(dx->device->CreateRootSignature(0, code->GetBufferPointer(), code->GetBufferSize(), IID_PPV_ARGS(&root)),
            "CreateRootSignature");
        return root;
    }

    DescriptorPage& BindHeaps(UINT reserve = textureCount) {
        auto& slot = *dx->slot;
        auto& heaps = slot.descriptors;
        if (slot.activeHeap < heaps.size()) {
            auto& page = heaps[slot.activeHeap];
            if (page.id) {
                if (page.used + reserve <= page.capacity && page.samplerCache.size() + reserve <= 2048)
                    return page;
                ++slot.activeHeap;
            }
        }
        if (slot.activeHeap == heaps.size()) {
            DescriptorPage page;
            page.views = MakeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, page.capacity, true);
            page.samplers = MakeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, 2048, true);
            heaps.push_back(std::move(page));
        }
        auto& page = heaps[slot.activeHeap];
        page.id = ++dx->heapId;
        page.used = 0;
        page.samplerCache.clear();
        ID3D12DescriptorHeap* pair[]{ page.views.Get(), page.samplers.Get() };
        Commands()->SetDescriptorHeaps(2, pair);
        // Null SRV and a valid fallback sampler for optional material maps.
        D3D12_SHADER_RESOURCE_VIEW_DESC nullView{};
        nullView.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        nullView.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        nullView.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        nullView.Texture2D.MipLevels = 1;
        dx->device->CreateShaderResourceView(nullptr, &nullView, page.views->GetCPUDescriptorHandleForHeapStart());
        ++page.used;
        return page;
    }

    D3D12_GPU_DESCRIPTOR_HANDLE TextureView(DescriptorPage& page, TextureBinding const& binding) {
        if (!binding.texture) return page.views->GetGPUDescriptorHandleForHeapStart();
        auto& resource = *binding.texture.resource;
        auto obj = UseResource(resource, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
        if (resource.descriptorPage != page.id || resource.viewFormat != binding.format) {
            D3D12_SHADER_RESOURCE_VIEW_DESC desc{};
            desc.Shader4ComponentMapping = (binding.format == DXGI_FORMAT_R8_UNORM)
                ? D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(0, 0, 0, 0)
                : D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            desc.Format = binding.format;
            desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            desc.Texture2D.MipLevels = resource.desc.MipLevels;
            auto offset = page.used++ * dx->viewStep;
            auto handle = page.views->GetCPUDescriptorHandleForHeapStart();
            handle.ptr += offset;
            dx->device->CreateShaderResourceView(obj, &desc, handle);
            resource.srv = page.views->GetGPUDescriptorHandleForHeapStart();
            resource.srv.ptr += offset;
            resource.descriptorPage = page.id;
            resource.viewFormat = binding.format;
        }
        return resource.srv;
    }

    D3D12_GPU_DESCRIPTOR_HANDLE SamplerView(DescriptorPage& page, TextureBinding const& binding) {
        auto& sampler = binding.texture ? binding.sampler : dx->compositorSampler;
        auto& cache = page.samplerCache;
        UINT i{};
        while (i < cache.size() && memcmp(&cache[i], &sampler, sizeof(sampler))) ++i;
        if (i == cache.size()) {
            auto cpu = page.samplers->GetCPUDescriptorHandleForHeapStart();
            cpu.ptr += i * dx->samplerStep;
            dx->device->CreateSampler(&sampler, cpu);
            cache.push_back(sampler);
        }
        auto gpu = page.samplers->GetGPUDescriptorHandleForHeapStart();
        gpu.ptr += i * dx->samplerStep;
        return gpu;
    }

    Slice UploadConstants(void const* data, UINT bytes) {
        if (!data || !bytes || bytes > 65536) XX_THROW("Invalid DX12 constants");
        auto slice = ReserveUpload((bytes + 255) & ~255u, D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT);
        memcpy(slice.Data(), data, bytes);
        memset(slice.Data() + bytes, 0, slice.size - bytes);
        return slice;
    }

    struct Stream {
        Slice slice;
        DX12Buffer fixed;
        UINT stride{};
        UINT offset{};

        void Update(void const* data, UINT count) {
            if (!count) return;
            if (!stride || !data || count > UINT_MAX / stride) XX_THROW("Invalid DX12 stream upload");
            fixed = {};
            offset = 0;
            slice = ReserveUpload(count * stride);
            memcpy(slice.Data(), data, slice.size);
        }

        D3D12_VERTEX_BUFFER_VIEW View(D3D12_RESOURCE_STATES state = D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER) const {
            if (fixed) {
                auto obj = UseResource(*fixed.resource, state);
                return { obj->GetGPUVirtualAddress() + offset, UINT(fixed.resource->desc.Width) - offset, stride };
            }
            if (slice.page) return { UseSlice(slice), slice.size, stride };
            return {};
        }
    };

    struct Binding {
        D3D_SHADER_INPUT_TYPE type;
        UINT slot;
        D3D12_SHADER_VISIBILITY visibility;
        bool unbounded{};
        UINT space{};
    };
}

void DX12BeginBindlessBatch(UINT reserveDescriptors) {
    BindHeaps(reserveDescriptors);
}

uint64_t DX12GetBindlessPageId() {
    auto& slot = *dx->slot;
    auto& heaps = slot.descriptors;
    if (slot.activeHeap < heaps.size()) {
        return heaps[slot.activeHeap].id;
    }
    return 0;
}

bool DX12CanReserveBindless(UINT reserveDescriptors) {
    auto& slot = *dx->slot;
    auto& heaps = slot.descriptors;
    if (slot.activeHeap < heaps.size()) {
        auto& page = heaps[slot.activeHeap];
        return page.id && page.used + reserveDescriptors <= page.capacity && page.samplerCache.size() + reserveDescriptors <= 2048;
    }
    return false;
}

DX12BindlessIndices DX12RegisterBindlessTexture(DX12Texture const& texture, D3D12_SAMPLER_DESC const& sampler,
    DXGI_FORMAT format) {
    if (!texture || texture.resource == dx->target.resource)
        XX_THROW("Invalid texture binding or sampling from active target");
    auto& page = BindHeaps(0);
    TextureBinding binding{ texture, sampler, format == DXGI_FORMAT_UNKNOWN ? texture.resource->desc.Format : format };
    auto srvGpu = TextureView(page, binding);
    auto sampGpu = SamplerView(page, binding);
    auto srvBase = page.views->GetGPUDescriptorHandleForHeapStart().ptr;
    auto sampBase = page.samplers->GetGPUDescriptorHandleForHeapStart().ptr;
    return {
        static_cast<uint32_t>((srvGpu.ptr - srvBase) / dx->viewStep),
        static_cast<uint32_t>((sampGpu.ptr - sampBase) / dx->samplerStep)
    };
}

struct DX12Pipeline::Impl {
    DX12Bytecode vs, ps;
    ComPtr<ID3D12RootSignature> root;
    std::vector<D3D12_INPUT_ELEMENT_DESC> layout;
    std::vector<std::string> semantics;
    std::vector<DX12Binding> bindings;
    bool usesHeap{};
    bool hasUnbounded{};
    D3D_PRIMITIVE_TOPOLOGY topology{ D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST };
    struct Variant { GraphicsState state; ComPtr<ID3D12PipelineState> pso; UINT64 submission{}; };
    std::vector<Variant> variants;
    Stream vertices, instances, indices{ {}, {}, 2 };
    std::array<Slice, constantCount> vertexConstants, pixelConstants;
    std::array<DX12Buffer, textureCount> buffers;
    std::array<Slice, textureCount> bufferSlices;

    void MakeRoot() {
        std::vector<D3D12_ROOT_PARAMETER> params(bindings.size());
        std::vector<D3D12_DESCRIPTOR_RANGE> ranges(bindings.size());
        for (size_t i = 0; i < bindings.size(); ++i) {
            auto const& b = bindings[i];
            auto& param = params[i];
            param.ParameterType = b.type;
            param.ShaderVisibility = b.visibility;
            if (b.type == D3D12_ROOT_PARAMETER_TYPE_CBV || b.type == D3D12_ROOT_PARAMETER_TYPE_SRV) {
                param.Descriptor.ShaderRegister = b.slot;
                param.Descriptor.RegisterSpace = b.space;
            } else if (b.type == D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE) {
                usesHeap = true;
                if (b.count != 1) hasUnbounded = true;
                ranges[i] = { b.rangeType, b.count, b.slot, b.space };
                param.DescriptorTable = { 1, &ranges[i] };
            } else {
                XX_THROW("Unsupported graphics shader resource");
            }
        }
        root = RootSignature(params, true);
    }

    Variant& GetVariant(GraphicsState state) {
        switch (topology) {
        case D3D_PRIMITIVE_TOPOLOGY_POINTLIST: state.type = D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT; break;
        case D3D_PRIMITIVE_TOPOLOGY_LINESTRIP:
        case D3D_PRIMITIVE_TOPOLOGY_LINELIST: state.type = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE; break;
        default: state.type = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        }
        if (!state.depth) state.depthFormat = DXGI_FORMAT_UNKNOWN;
        for (auto& v : variants) if (v.state == state) return v;
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = root.Get();
        desc.VS = { vs.data, vs.size };
        desc.PS = { ps.data, ps.size };
        desc.InputLayout = { layout.data(), UINT(layout.size()) };
        desc.BlendState.RenderTarget[0] = state.blend;
        desc.SampleMask = UINT_MAX;
        desc.SampleDesc.Count = state.samples;
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = state.cull;
        desc.RasterizerState.FrontCounterClockwise = state.frontCCW;
        desc.RasterizerState.DepthClipEnable = TRUE;
        desc.RasterizerState.MultisampleEnable = state.multisample;
        desc.DepthStencilState.DepthEnable = state.depth;
        desc.DepthStencilState.DepthWriteMask = state.depthWrite ? D3D12_DEPTH_WRITE_MASK_ALL : D3D12_DEPTH_WRITE_MASK_ZERO;
        desc.DepthStencilState.DepthFunc = state.comparison;
        desc.DSVFormat = state.depthFormat;
        desc.PrimitiveTopologyType = state.type;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = state.format;
        Variant variant{ state };
        CheckDX(dx->device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&variant.pso)), "CreateGraphicsPipelineState");
        return variants.emplace_back(std::move(variant));
    }

    void BindState(ID3D12GraphicsCommandList* list, GraphicsState const& state) {
        auto& variant = GetVariant(state);
        if (variant.submission != dx->serial) {
            dx->slot->keep.emplace_back(variant.pso.Get());
            dx->slot->keep.emplace_back(root.Get());
            variant.submission = dx->serial;
        }
        list->SetPipelineState(variant.pso.Get());
        list->SetGraphicsRootSignature(root.Get());
    }

    void Prepare(bool indexed) {
        BindTarget();
        auto list = Commands();
        BindState(list, dx->graphics);
        auto page = usesHeap ? &BindHeaps(hasUnbounded ? 0u : textureCount) : nullptr;
        for (UINT i = 0; i < bindings.size(); ++i) {
            auto const& b = bindings[i];
            if (b.type == D3D12_ROOT_PARAMETER_TYPE_CBV) {
                auto& slice = (b.visibility == D3D12_SHADER_VISIBILITY_PIXEL ? pixelConstants : vertexConstants)[b.slot];
                if (!slice.page) XX_THROW("Unbound graphics constants");
                list->SetGraphicsRootConstantBufferView(i, UseSlice(slice));
            } else if (b.type == D3D12_ROOT_PARAMETER_TYPE_SRV) {
                if (bufferSlices[b.slot].page) {
                    list->SetGraphicsRootShaderResourceView(i, UseSlice(bufferSlices[b.slot]));
                } else {
                    if (!buffers[b.slot]) XX_THROW("Unbound structured buffer");
                    auto buffer = UseResource(*buffers[b.slot].resource, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
                    list->SetGraphicsRootShaderResourceView(i, buffer->GetGPUVirtualAddress());
                }
            } else if (b.count != 1) {
                list->SetGraphicsRootDescriptorTable(i, b.rangeType == D3D12_DESCRIPTOR_RANGE_TYPE_SRV
                    ? page->views->GetGPUDescriptorHandleForHeapStart()
                    : page->samplers->GetGPUDescriptorHandleForHeapStart());
            } else {
                auto& binding = dx->textures[b.slot];
                list->SetGraphicsRootDescriptorTable(i, b.rangeType == D3D12_DESCRIPTOR_RANGE_TYPE_SRV
                    ? TextureView(*page, binding) : SamplerView(*page, binding));
            }
        }
        list->IASetPrimitiveTopology(topology);
        if (!layout.empty()) {
            D3D12_VERTEX_BUFFER_VIEW views[]{ vertices.View(), instances.View() };
            list->IASetVertexBuffers(0, 2, views);
        }
        if (indexed) {
            auto buffer = indices.View(D3D12_RESOURCE_STATE_INDEX_BUFFER);
            if (!buffer.BufferLocation) XX_THROW("Missing index buffer");
            D3D12_INDEX_BUFFER_VIEW view{ buffer.BufferLocation, buffer.SizeInBytes,
                indices.stride == 2 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT };
            list->IASetIndexBuffer(&view);
        }
    }
};

DX12Pipeline::DX12Pipeline() = default;
DX12Pipeline::~DX12Pipeline() = default;
DX12Pipeline::DX12Pipeline(DX12Pipeline&&) noexcept = default;
DX12Pipeline& DX12Pipeline::operator=(DX12Pipeline&&) noexcept = default;
void DX12Pipeline::Reset() { impl.reset(); }

DX12Bytecode DX12GetShaderBytecode(size_t offset, size_t size) {
    static Data const unpacked = [] {
        Data d;
        ZstdDecompress(Span(const_cast<uint8_t*>(shader_pack::zst), sizeof(shader_pack::zst)), d);
        return d;
    }();
    if (offset + size > unpacked.len) XX_THROW("Invalid shader pack slice");
    return { unpacked.buf + offset, size };
}

void DX12Pipeline::Init(DX12Bytecode vs, DX12Bytecode ps,
    std::initializer_list<DX12Binding> bindings,
    std::initializer_list<DX12InputElement> elements,
    UINT vertexStride, UINT instanceStride) {
    if (!DX12GetDevice()) XX_THROW("DX12Pipeline requires DX12Init");
    auto p = std::make_unique<Impl>();
    p->vs = vs;
    p->ps = ps;
    p->bindings.assign(bindings.begin(), bindings.end());
    p->MakeRoot();
    p->semantics.reserve(elements.size());
    for (auto& e : elements) {
        auto& name = p->semantics.emplace_back(e.semanticName);
        p->layout.push_back({ name.c_str(), e.semanticIndex, e.format, e.inputSlot, e.byteOffset,
            e.perInstance ? D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA : D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA,
            e.perInstance ? e.instanceStepRate : 0 });
    }
    p->vertices.stride = vertexStride;
    p->instances.stride = instanceStride;
    impl = std::move(p);
}

void DX12Pipeline::UpdateVertices(void const* data, UINT count) { impl->vertices.Update(data, count); }
void DX12Pipeline::UpdateInstances(void const* data, UINT count) { impl->instances.Update(data, count); }
void* DX12Pipeline::MapInstances(UINT count) {
    if (!count || !impl->instances.stride || count > UINT_MAX / impl->instances.stride) XX_THROW("Invalid DX12 instance map");
    impl->instances.fixed = {};
    impl->instances.offset = 0;
    impl->instances.slice = ReserveUpload(count * impl->instances.stride);
    return impl->instances.slice.Data();
}
void DX12Pipeline::UpdateIndices(uint16_t const* data, UINT count) {
    impl->indices.stride = 2;
    impl->indices.Update(data, count);
}
void DX12Pipeline::ShareVertices(DX12Pipeline const& other) { impl->vertices = other.impl->vertices; }
void DX12Pipeline::SetVertexBuffer(DX12Buffer const& buffer, UINT stride) { impl->vertices = { {}, buffer, stride }; }
void DX12Pipeline::SetInstanceBuffer(DX12Buffer const& buffer, UINT firstInstance) {
    auto stride = impl->instances.stride;
    if (!buffer || !stride || firstInstance >= buffer.resource->desc.Width / stride) XX_THROW("Invalid instance buffer");
    impl->instances = { {}, buffer, stride, firstInstance * stride };
}
void DX12Pipeline::SetIndexBuffer(DX12Buffer const& buffer, DXGI_FORMAT format) {
    if (format != DXGI_FORMAT_R16_UINT && format != DXGI_FORMAT_R32_UINT) XX_THROW("Invalid index format");
    impl->indices = { {}, buffer, format == DXGI_FORMAT_R16_UINT ? 2u : 4u };
}
void DX12Pipeline::DrawIndirect(DX12Buffer const& arguments, UINT maxCommandCount, UINT offset) {
    if (!arguments || !maxCommandCount || offset % 4 ||
        UINT64(offset) + UINT64(maxCommandCount) * sizeof(D3D12_DRAW_ARGUMENTS) > arguments.resource->desc.Width)
        XX_THROW("Invalid DX12 draw arguments");
    impl->Prepare(false);
    if (!dx->drawSignature) {
        D3D12_INDIRECT_ARGUMENT_DESC argument{};
        argument.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW;
        D3D12_COMMAND_SIGNATURE_DESC desc{};
        desc.ByteStride = sizeof(D3D12_DRAW_ARGUMENTS);
        desc.NumArgumentDescs = 1;
        desc.pArgumentDescs = &argument;
        CheckDX(dx->device->CreateCommandSignature(&desc, nullptr, IID_PPV_ARGS(&dx->drawSignature)),
                "CreateDrawCommandSignature");
    }
    auto object = UseResource(*arguments.resource, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
    Commands()->ExecuteIndirect(dx->drawSignature.Get(), maxCommandCount, object, offset, nullptr, 0);
}
void DX12Pipeline::SetBuffer(UINT slot, DX12Buffer const& buffer) {
    impl->buffers.at(slot) = buffer;
    impl->bufferSlices.at(slot) = {};
}
void DX12Pipeline::SetBufferData(UINT slot, void const* data, UINT bytes) {
    if (!data || !bytes) XX_THROW("Invalid DX12 buffer data");
    auto slice = ReserveUpload(bytes);
    memcpy(slice.Data(), data, bytes);
    impl->buffers.at(slot) = {};
    impl->bufferSlices.at(slot) = slice;
}
void* DX12Pipeline::MapBufferData(UINT slot, UINT bytes) {
    if (!bytes) XX_THROW("Invalid DX12 buffer map");
    auto slice = ReserveUpload(bytes);
    impl->buffers.at(slot) = {};
    impl->bufferSlices.at(slot) = slice;
    return slice.Data();
}
void DX12Pipeline::SetConstants(UINT slot, void const* data, UINT bytes, bool setVertex, bool setPixel) {
    auto slice = UploadConstants(data, bytes);
    if (setVertex) impl->vertexConstants.at(slot) = slice;
    if (setPixel) impl->pixelConstants.at(slot) = slice;
}
void DX12Pipeline::Bind(D3D_PRIMITIVE_TOPOLOGY topology) { impl->topology = topology; }
void DX12Pipeline::Draw(UINT count, UINT instances, UINT firstVertex) {
    impl->Prepare(false);
    if (dx->traceDraws) RecordDxDraw(count, instances, false, impl->usesHeap, DX12GetBindlessPageId());
    Commands()->DrawInstanced(count, instances, firstVertex, 0);
}
void DX12Pipeline::DrawIndexed(UINT count, UINT instances, UINT start) {
    impl->Prepare(true);
    if (dx->traceDraws) RecordDxDraw(count, instances, true, impl->usesHeap, DX12GetBindlessPageId());
    Commands()->DrawIndexedInstanced(count, instances, start, 0, 0);
}

void DX12Compute::Init(DX12Bytecode cs) {
    if (!dx->computeRoot) {
        std::vector<D3D12_ROOT_PARAMETER> params(7);
        params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
        for (UINT i = 0; i < 6; ++i) {
            params[i + 1].ParameterType = i < 2 ? D3D12_ROOT_PARAMETER_TYPE_SRV : D3D12_ROOT_PARAMETER_TYPE_UAV;
            params[i + 1].Descriptor.ShaderRegister = i < 2 ? i : i - 2;
        }
        dx->computeRoot = RootSignature(params, false);
    }
    D3D12_COMPUTE_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = dx->computeRoot.Get();
    desc.CS = { cs.data, cs.size };
    CheckDX(dx->device->CreateComputePipelineState(&desc, IID_PPV_ARGS(&pso)), "CreateComputePipelineState");
}

void DX12Compute::Dispatch(UINT x, UINT y, std::initializer_list<DX12Buffer> srvs,
    std::initializer_list<DX12Buffer> uavs, void const* constants, UINT bytes) {
    BindCompute(srvs, uavs, constants, bytes);
    Commands()->Dispatch(x, y, 1);
}

void DX12Compute::DispatchIndirect(DX12Buffer const& arguments,
    std::initializer_list<DX12Buffer> srvs, std::initializer_list<DX12Buffer> uavs,
    void const* constants, UINT bytes) {
    CheckBuffer(arguments, sizeof(D3D12_DISPATCH_ARGUMENTS), 0);
    BindCompute(srvs, uavs, constants, bytes);
    if (!dx->dispatchSignature) {
        D3D12_COMMAND_SIGNATURE_DESC desc{};
        D3D12_INDIRECT_ARGUMENT_DESC arg{};
        arg.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH;
        desc.ByteStride = sizeof(D3D12_DISPATCH_ARGUMENTS);
        desc.NumArgumentDescs = 1;
        desc.pArgumentDescs = &arg;
        CheckDX(dx->device->CreateCommandSignature(&desc, nullptr, IID_PPV_ARGS(&dx->dispatchSignature)), "CreateCommandSignature");
    }
    auto object = UseResource(*arguments.resource, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
    Commands()->ExecuteIndirect(dx->dispatchSignature.Get(), 1, object, 0, nullptr, 0);
}

void DX12Compute::BindCompute(std::initializer_list<DX12Buffer> srvs,
    std::initializer_list<DX12Buffer> uavs, void const* constants, UINT bytes) {
    if (!pso || srvs.size() > 2 || uavs.size() > 4) XX_THROW("Invalid compute pipeline bindings");
    auto list = Commands();
    dx->slot->keep.emplace_back(pso.Get());
    list->SetPipelineState(pso.Get());
    list->SetComputeRootSignature(dx->computeRoot.Get());
    if (bytes) list->SetComputeRootConstantBufferView(0, UploadConstants(constants, bytes).Address());
    UINT index = 1;
    for (auto& srv : srvs) {
        if (!srv) XX_THROW("Missing compute input");
        auto object = UseResource(*srv.resource, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        list->SetComputeRootShaderResourceView(index++, object->GetGPUVirtualAddress());
    }
    index = 3;
    for (auto& uav : uavs) {
        if (!uav || !(uav.resource->desc.Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS))
            XX_THROW("Missing compute output");
        auto object = UseResource(*uav.resource, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        list->SetComputeRootUnorderedAccessView(index++, object->GetGPUVirtualAddress());
    }
}

void DX12Timestamps::Init(UINT n) {
    if (!n || n > UINT_MAX / 8) XX_THROW("Invalid timestamp count");
    D3D12_QUERY_HEAP_DESC desc{ D3D12_QUERY_HEAP_TYPE_TIMESTAMP, n };
    CheckDX(dx->device->CreateQueryHeap(&desc, IID_PPV_ARGS(&heap)), "CreateQueryHeap");
    readback = Allocate(BufferDesc(n * 8), D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
    count = n;
    pending = 0;
}
void DX12Timestamps::Write(UINT index) {
    if (index >= count) XX_THROW("Timestamp index out of bounds");
    Commands()->EndQuery(heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, index);
    dx->slot->keep.emplace_back(heap.Get());
}
void DX12Timestamps::Resolve() {
    Commands()->ResolveQueryData(heap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, count, readback.Get(), 0);
    dx->slot->keep.emplace_back(heap.Get());
    dx->slot->keep.emplace_back(readback.Get());
    pending = dx->serial;
}
bool DX12Timestamps::TryRead(UINT64* ticks) const {
    if (!pending || Completed() < pending) return false;
    ReadRows(readback.Get(), ticks, 0, 0, count * 8, 1);
    return true;
}
UINT64 DX12Timestamps::Frequency() const {
    UINT64 frequency{};
    CheckDX(dx->queue->GetTimestampFrequency(&frequency), "GetTimestampFrequency");
    return frequency;
}

ID3D12Device* DX12GetDevice() { return dx ? dx->device.Get() : nullptr; }
IDXGIAdapter1* DX12GetAdapter() { return dx ? dx->adapter.Get() : nullptr; }
D3D_FEATURE_LEVEL DX12GetFeatureLevel() { return dx ? dx->level : D3D_FEATURE_LEVEL{}; }

namespace {
    void MakeBackBuffer() {
        for (UINT i = 0; i < frameCount; ++i) {
            auto& r = dx->output[i].resource;
            r = std::make_shared<DX12Resource>();
            CheckDX(dx->swapChain->GetBuffer(i, IID_PPV_ARGS(&r->object)), "Get swapchain buffer");
            r->desc = r->object->GetDesc();
            r->state = D3D12_RESOURCE_STATE_PRESENT;
        }
        dx->scene.Init(dx->backBufferWidth, dx->backBufferHeight, dx->format, true, 1, dx->clearColor);
        DX12BindBackBuffer();
        DX12Clear(dx->clearColor);
    }

    void ReleaseTargets() {
        DX12WaitIdle();
        DX12UnbindShaderResources();
        for (auto& slot : dx->slots) slot.keep.clear();
        dx->target = dx->scene = {};
        dx->depthTargets = {};
        for (auto& output : dx->output) output = {};
    }

    void ReleaseOutputBuffers() {
        ReleaseTargets();
        dx->swapChain3.Reset();
        dx->swapChain.Reset();
    }

    bool MonitorSupportsHDR() {
        if (!dx->factory || !dx->hwnd) return false;
        auto monitor = MonitorFromWindow(dx->hwnd, MONITOR_DEFAULTTONEAREST);
        for (UINT adapterIndex = 0;; ++adapterIndex) {
            ComPtr<IDXGIAdapter1> adapter;
            auto hr = dx->factory->EnumAdapters1(adapterIndex, &adapter);
            if (hr == DXGI_ERROR_NOT_FOUND) break;
            if (FAILED(hr)) continue;
            for (UINT outputIndex = 0;; ++outputIndex) {
                ComPtr<IDXGIOutput> output;
                hr = adapter->EnumOutputs(outputIndex, &output);
                if (hr == DXGI_ERROR_NOT_FOUND) break;
                if (FAILED(hr)) continue;
                DXGI_OUTPUT_DESC outputDesc{};
                if (FAILED(output->GetDesc(&outputDesc)) || outputDesc.Monitor != monitor) continue;
                ComPtr<IDXGIOutput6> output6;
                if (FAILED(output.As(&output6))) return false;
                DXGI_OUTPUT_DESC1 desc1{};
                if (FAILED(output6->GetDesc1(&desc1))) return false;
                return desc1.BitsPerColor >= 10
                    && (desc1.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020
                        || desc1.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709);
            }
        }
        return false;
    }

    HRESULT CreateSwapChain(bool useHDR) {
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = static_cast<UINT>(dx->backBufferWidth);
        desc.Height = static_cast<UINT>(dx->backBufferHeight);
        desc.Format = useHDR ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = frameCount;
        desc.Scaling = DXGI_SCALING_STRETCH;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
        desc.Flags = dx->tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
        auto hr = dx->factory->CreateSwapChainForHwnd(dx->queue.Get(), dx->hwnd, &desc, nullptr, nullptr, &dx->swapChain);
        if (FAILED(hr) && desc.Flags) {
            dx->tearingSupported = false;
            desc.Flags = 0;
            hr = dx->factory->CreateSwapChainForHwnd(dx->queue.Get(), dx->hwnd, &desc, nullptr, nullptr, &dx->swapChain);
        }
        if (FAILED(hr)) return hr;

        // SystemWindow handles Alt+Enter itself; keep DXGI from also entering exclusive fullscreen.
        hr = dx->factory->MakeWindowAssociation(dx->hwnd, DXGI_MWA_NO_ALT_ENTER);
        if (FAILED(hr)) return hr;

        if (FAILED(dx->swapChain.As(&dx->swapChain3))) return E_NOINTERFACE;
        auto colorSpace = useHDR ? DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709
            : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
        UINT support{};
        hr = dx->swapChain3->CheckColorSpaceSupport(colorSpace, &support);
        if (FAILED(hr) || !(support & DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT)) return E_INVALIDARG;
        hr = dx->swapChain3->SetColorSpace1(colorSpace);
        if (FAILED(hr)) return hr;
        dx->format = desc.Format;
        dx->colorSpace = colorSpace;
        return S_OK;
    }

    bool RecreateSwapChain() {
        auto hadOldOutput = static_cast<bool>(dx->swapChain);
        auto oldHDR = dx->hdrActive;
        auto oldStatus = dx->outputStatus;
        ReleaseOutputBuffers();
        dx->currentMonitor = MonitorFromWindow(dx->hwnd, MONITOR_DEFAULTTONEAREST);
        dx->hdrAvailable = MonitorSupportsHDR();
        auto requestHDR = dx->requestedMode == DX12OutputMode::HDR
            || (dx->requestedMode == DX12OutputMode::Auto && dx->hdrAvailable);
        auto hr = requestHDR && dx->hdrAvailable ? CreateSwapChain(true) : E_FAIL;
        if (SUCCEEDED(hr)) {
            dx->hdrActive = true;
            dx->outputStatus = "HDR scRGB";
        }
        else {
            ReleaseOutputBuffers();
            dx->hdrActive = false;
            hr = CreateSwapChain(false);
            if (FAILED(hr)) {
                ReleaseOutputBuffers();
                if (hadOldOutput) {
                    dx->hdrActive = oldHDR;
                    auto rollbackHr = CreateSwapChain(oldHDR);
                    if (SUCCEEDED(rollbackHr)) {
                        try {
                            MakeBackBuffer();
                            dx->outputStatus = std::format("{}; requested output failed, retained previous mode", oldStatus);
                            dx->outputDirty = false;
                            return true;
                        }
                        catch (...) {
                            ReleaseOutputBuffers();
                        }
                    }
                }
                dx->outputStatus = "Swapchain creation failed";
                dx->outputDirty = hadOldOutput;
                return false;
            }
            if (dx->requestedMode == DX12OutputMode::HDR) {
                dx->outputStatus = dx->hdrAvailable ? "HDR setup failed; using SDR" : "HDR unavailable; using SDR";
            }
            else if (dx->requestedMode == DX12OutputMode::Auto && !dx->hdrAvailable) {
                dx->outputStatus = "HDR display inactive; using SDR";
            }
            else {
                dx->outputStatus = "SDR";
            }
        }
        try {
            MakeBackBuffer();
        }
        catch (...) {
            ReleaseOutputBuffers();
            dx->outputStatus = "Output buffers unavailable";
            dx->outputDirty = hadOldOutput;
            return false;
        }
        dx->outputDirty = false;
        dx->nextOutputCheck = GetTickCount64() + 1000;
        return true;
    }

}

char const* DX12OutputModeName(DX12OutputMode mode) {
    switch (mode) {
    case DX12OutputMode::SDR: return "SDR";
    case DX12OutputMode::HDR: return "HDR";
    default: return "Auto";
    }
}

std::string DX12GetInitError() {
    return lastDx12InitError;
}

bool DX12Init(void* hwnd, int width, int height, DX12OutputConfig const& config) {
    lastDx12InitError.clear();
    if (!hwnd || width <= 0 || height <= 0) {
        SetDx12InitError(std::format("Invalid window handle or size ({}x{})", width, height));
        return false;
    }
    DX12Shutdown();
    dx = new DX12State;
    dx->onDeviceDiagnostic = config.onDeviceDiagnostic;
    dx->traceDraws = config.traceDraws;
    dx->hwnd = static_cast<HWND>(hwnd);
    dx->backBufferWidth = width;
    dx->backBufferHeight = height;
    dx->requestedMode = config.mode;
    dx->vsync = config.vsync;
    dx->offscreen = config.offscreen;
    dx->clearColor = config.clearColor;
    dx->paperWhiteNits = std::clamp(config.paperWhiteNits, 80.f, 1000.f);
    if (std::isfinite(config.maxFrameRate) && config.maxFrameRate > 0.f) {
        dx->maxFrameRate = float(std::clamp<double>(config.maxFrameRate, 1.0, 1000.0));
        dx->frameInterval = 1.0 / dx->maxFrameRate;
    }
    if (std::isfinite(config.startupDelayMs) && config.startupDelayMs > 0.f)
        dx->startupDelay = std::clamp<double>(config.startupDelayMs, 0.0, 2000.0) / 1000.0;

    try {
        if (config.dred) {
            ComPtr<ID3D12DeviceRemovedExtendedDataSettings> settings;
            if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&settings)))) {
                settings->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
                settings->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            }
        }
        bool debugLayer = config.debugLayer || GetEnvironmentVariableW(L"XX12_DEBUG", nullptr, 0) != 0;
        if (debugLayer) {
            ComPtr<ID3D12Debug> debug;
            CheckDX(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)), "DX12 debug layer");
            debug->EnableDebugLayer();
        }
        CheckDX(CreateDXGIFactory2(0, IID_PPV_ARGS(&dx->factory)), "CreateDXGIFactory2");
        UINT hardwareOrdinal{};
        UINT hardwareCount{};
        std::string attempts;
        UINT initRetries = std::clamp<UINT>(config.initRetries, 1u, 8u);
        for (UINT i = 0;; ++i) {
            auto hr = dx->factory->EnumAdapters1(i, &dx->adapter);
            if (hr == DXGI_ERROR_NOT_FOUND) break;
            CheckDX(hr, "EnumAdapters1");
            DXGI_ADAPTER_DESC1 adapter{};
            CheckDX(dx->adapter->GetDesc1(&adapter), "Get adapter description");
            if (adapter.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
            if (config.adapterVendorId && adapter.VendorId != config.adapterVendorId) continue;
            if (config.adapterIndex >= 0 && hardwareOrdinal++ != UINT(config.adapterIndex)) continue;
            ++hardwareCount;
            if (adapter.VendorId == 0x1002 && config.isolateAmdShaderCache) dx->amdCache.Init();
            HRESULT deviceHr = E_FAIL;
            for (UINT attempt = 1; attempt <= initRetries; ++attempt) {
                dx->device.Reset();
                deviceHr = D3D12CreateDevice(dx->adapter.Get(), D3D_FEATURE_LEVEL_11_0,
                    IID_PPV_ARGS(&dx->device));
                if (!attempts.empty()) attempts += "\n";
                attempts += std::format("{} (adapter {}, attempt {}): HRESULT 0x{:08X}",
                    AdapterName(adapter), i, attempt, static_cast<UINT>(deviceHr));
                if (config.onDeviceAttempt) config.onDeviceAttempt(i, adapter, attempt, deviceHr);
                if (SUCCEEDED(deviceHr)) break;
                if (attempt != initRetries) Sleep(50u * attempt);
            }
            if (SUCCEEDED(deviceHr)) break;
        }
        if (!dx->device) {
            if (hardwareCount == 0)
                SetDx12InitError("No usable hardware adapter was found (software adapters are ignored; "
                    "a D3D12-capable GPU or VM graphics device is required).");
            else
                SetDx12InitError("D3D12 device creation failed on every adapter:\n" + attempts);
            DX12Shutdown();
            return false;
        }
        if (debugLayer) CheckDX(dx->device.As(&dx->diagnostics), "DX12 validation queue");
        D3D_FEATURE_LEVEL levels[]{ D3D_FEATURE_LEVEL_12_2, D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0,
            D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
        D3D12_FEATURE_DATA_FEATURE_LEVELS info{ UINT(std::size(levels)), levels };
        CheckDX(dx->device->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS, &info, sizeof(info)), "Feature level");
        dx->level = info.MaxSupportedFeatureLevel;
        D3D12_FEATURE_DATA_SHADER_MODEL sm{ D3D_SHADER_MODEL_6_0 };
        if (FAILED(dx->device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &sm, sizeof(sm)))
            || sm.HighestShaderModel < D3D_SHADER_MODEL_6_0) {
            XX_LOG_ERROR("DX12 device does not support Shader Model 6.0");
            SetDx12InitError("The selected D3D12 device does not support Shader Model 6.0.");
            DX12Shutdown();
            return false;
        }
        D3D12_COMMAND_QUEUE_DESC queue{};
        CheckDX(dx->device->CreateCommandQueue(&queue, IID_PPV_ARGS(&dx->queue)), "CreateCommandQueue");
        dx->event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!dx->event) XX_THROW("Cannot create DX12 event");
        CheckDX(dx->device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&dx->fence)), "CreateFence");
        for (auto& slot : dx->slots)
            CheckDX(dx->device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&slot.allocator)), "CreateCommandAllocator");
        CheckDX(dx->device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, dx->slots[0].allocator.Get(),
            nullptr, IID_PPV_ARGS(&dx->list)), "CreateCommandList");
        CheckDX(dx->list->Close(), "Close initial command list");
        dx->viewStep = dx->device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        dx->samplerStep = dx->device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
        dx->rtv = MakeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, false);
        dx->dsv = MakeHeap(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1, false);
        ComPtr<IDXGIFactory5> factory5;
        if (SUCCEEDED(dx->factory.As(&factory5))) {
            BOOL tearing{};
            if (SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,
                &tearing, sizeof(tearing)))) {
                dx->tearingSupported = tearing != FALSE;
            }
        }

        if (!RecreateSwapChain()) {
            SetDx12InitError(std::format("Swap-chain creation failed: {}", dx->outputStatus));
            DX12Shutdown();
            return false;
        }

        auto& sampler = dx->compositorSampler;
        sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        sampler.MaxLOD = D3D12_FLOAT32_MAX;
        sampler.MaxAnisotropy = 1;
        sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        dx->compositor.Init(g_shader_compositor_vs, g_shader_compositor_ps, {
            DX12Binding::CBV(0, D3D12_SHADER_VISIBILITY_PIXEL),
            DX12Binding::Texture(0),
            DX12Binding::Sampler(0),
        });
        DX12SetBlend({ BlendFactor::One, BlendFactor::OneMinusSrcAlpha, BlendOp::Add });
    }
    catch (std::exception const& e) {
        SetDx12InitError(std::format("{}", e.what()));
        if (FAILED(DX12Shutdown())) return false;
        throw;
    }
    catch (std::string const& e) {
        SetDx12InitError(e);
        if (FAILED(DX12Shutdown())) return false;
        throw;
    }
    catch (...) {
        SetDx12InitError("Unknown exception during D3D12 initialization.");
        if (FAILED(DX12Shutdown())) return false;
        throw;
    }
    return true;
}

void DX12Resize(int width, int height) {
    if (!dx || !dx->swapChain || width <= 0 || height <= 0) return;
    ReleaseTargets();
    auto flags = dx->tearingSupported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
    CheckDX(dx->swapChain->ResizeBuffers(0, UINT(width), UINT(height), dx->format, flags), "ResizeBuffers");
    dx->backBufferWidth = width;
    dx->backBufferHeight = height;
    MakeBackBuffer();
}

bool DX12SetOutputMode(DX12OutputMode mode) {
    if (!dx || !dx->swapChain) return false;
    if (mode != dx->requestedMode) {
        dx->requestedMode = mode;
        dx->outputDirty = true;
    }
    return true;
}

void DX12RefreshOutput() {
    if (!dx || !dx->swapChain || !dx->hwnd) return;
    auto now = GetTickCount64();
    if (now >= dx->nextOutputCheck) {
        auto monitor = MonitorFromWindow(dx->hwnd, MONITOR_DEFAULTTONEAREST);
        auto hdrAvailable = MonitorSupportsHDR();
        if (monitor != dx->currentMonitor || hdrAvailable != dx->hdrAvailable) {
            dx->currentMonitor = monitor;
            dx->hdrAvailable = hdrAvailable;
            dx->outputDirty = true;
        }
        dx->nextOutputCheck = now + 1000;
    }
    if (dx->outputDirty && !RecreateSwapChain()) {
        dx->outputStatus = "Output change failed";
        XX_LOG_ERROR(dx->outputStatus);
    }
}

DX12OutputInfo DX12GetOutputInfo() {
    if (!dx) return {};
    return { dx->requestedMode, dx->format, dx->colorSpace, dx->hdrActive, dx->hdrAvailable,
        dx->vsync, dx->tearingSupported, dx->maxFrameRate, dx->paperWhiteNits, dx->outputStatus };
}

void DX12SetVSync(bool enabled) { dx->vsync = enabled; }

void DX12SetMaxFrameRate(float maxFrameRate) {
    if (!dx) return;
    dx->maxFrameRate = std::isfinite(maxFrameRate) && maxFrameRate > 0.f
        ? float(std::clamp<double>(maxFrameRate, 1.0, 1000.0)) : 0.f;
    dx->frameInterval = dx->maxFrameRate > 0.f ? 1.0 / dx->maxFrameRate : 0.0;
    dx->nextFrame = {};
}
void DX12SetPaperWhite(float nits) { dx->paperWhiteNits = std::clamp(nits, 80.f, 1000.f); }


void DX12Compose() {
    auto output = DX12GetOutputTexture();
    if (!output) return;
    auto blend = dx->graphics.blend;
    DX12BindRenderTarget(output);
    DX12SetBlend({ BlendFactor::One, BlendFactor::Zero, BlendOp::Add });
    dx->compositor.Bind();
    float constants[]{ dx->paperWhiteNits / 80.f, dx->hdrActive ? 1.f : 0.f, 0, 0 };
    dx->compositor.SetConstants(0, constants, sizeof(constants));
    DX12BindTexture(0, dx->scene, dx->compositorSampler);
    dx->compositor.Draw(3);
    UseResource(*output.resource, D3D12_RESOURCE_STATE_PRESENT);
    DX12BindBackBuffer();
    DX12SetBlendDesc(blend);
}

DX12BackbufferData DX12ReadbackOutput(bool compose) {
    DX12BackbufferData result;
    if (!dx || !dx->swapChain) return result;
    if (compose) DX12Compose();
    auto output = DX12GetOutputTexture();
    if (!output || !output.resource || !output.resource->object) return result;

    auto desc = output.resource->desc;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT numRows{};
    UINT64 rowSizeInBytes{}, totalBytes{};
    dx->device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, &numRows, &rowSizeInBytes, &totalBytes);

    auto readback = Allocate(BufferDesc(totalBytes), D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
    UseResource(*output.resource, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_TEXTURE_COPY_LOCATION src{};
    src.pResource = output.resource->object.Get();
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src.SubresourceIndex = 0;
    D3D12_TEXTURE_COPY_LOCATION dst{};
    dst.pResource = readback.Get();
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint = footprint;
    Commands()->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
    UseResource(*output.resource, D3D12_RESOURCE_STATE_PRESENT);

    Execute();
    Retire();
    DX12WaitIdle();

    void* mapped{};
    D3D12_RANGE range{ 0, static_cast<SIZE_T>(totalBytes) };
    CheckDX(readback->Map(0, &range, &mapped), "Map backbuffer readback");
    result.width = static_cast<UINT>(desc.Width);
    result.height = desc.Height;
    result.rowPitch = static_cast<UINT>(rowSizeInBytes);
    result.hdr = dx->hdrActive && desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT;
    result.paperWhiteNits = dx->paperWhiteNits;
    result.pixels.resize(static_cast<size_t>(result.rowPitch) * result.height);
    auto const* srcBytes = static_cast<uint8_t const*>(mapped);
    for (UINT y = 0; y < result.height; ++y) {
        std::memcpy(result.pixels.data() + static_cast<size_t>(y) * result.rowPitch,
            srcBytes + static_cast<size_t>(y) * footprint.Footprint.RowPitch,
            result.rowPitch);
    }
    D3D12_RANGE empty{};
    readback->Unmap(0, &empty);
    return result;
}

int32_t DX12RequestOutputReadback() {
    if (!dx || !dx->swapChain) return -1;
    std::lock_guard<std::mutex> lock(dx->readbackMutex);
    for (uint32_t i = 0; i < DX12State::cReadbackSlots; ++i) {
        if (dx->readbackPool[i].state == DX12State::ReadbackSlot::Free) {
            dx->readbackPool[i].state = DX12State::ReadbackSlot::Queued;
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

DX12ReadbackHandle DX12AcquireCompletedReadback() {
    DX12ReadbackHandle handle;
    if (!dx || !dx->fence) return handle;
    UINT64 const completed = Completed();
    uint32_t found = UINT32_MAX;
    ID3D12Resource* res = nullptr;
    UINT64 totalBytes = 0;
    {
        std::lock_guard<std::mutex> lock(dx->readbackMutex);
        for (uint32_t i = 0; i < DX12State::cReadbackSlots; ++i) {
            auto& s = dx->readbackPool[i];
            if (s.state == DX12State::ReadbackSlot::InFlight && completed >= s.fence && s.buffer) {
                s.state = DX12State::ReadbackSlot::InUse;
                found = i;
                res = s.buffer.Get();
                totalBytes = s.totalBytes;
                handle.slot = i;
                handle.width = s.width;
                handle.height = s.height;
                handle.rowPitch = s.rowPitch;
                handle.hdr = s.hdr;
                handle.paperWhiteNits = s.paperWhiteNits;
                break;
            }
        }
    }
    if (found == UINT32_MAX) return {};
    void* mapped{};
    D3D12_RANGE range{ 0, static_cast<SIZE_T>(totalBytes) };
    HRESULT hr = res->Map(0, &range, &mapped);
    if (FAILED(hr)) {
        std::lock_guard<std::mutex> lock(dx->readbackMutex);
        dx->readbackPool[found].state = DX12State::ReadbackSlot::Free;
        return {};
    }
    handle.data = mapped;
    return handle;
}

void DX12ReleaseReadback(DX12ReadbackHandle const& handle) {
    if (!dx || handle.slot >= DX12State::cReadbackSlots) return;
    auto& s = dx->readbackPool[handle.slot];
    if (s.buffer && handle.data) {
        D3D12_RANGE empty{};
        s.buffer->Unmap(0, &empty);
    }
    std::lock_guard<std::mutex> lock(dx->readbackMutex);
    s.state = DX12State::ReadbackSlot::Free;
}

void DX12Present() {
    if (!dx || !dx->swapChain) return;
    PaceFrame();
    // Test-only offscreen mode keeps the normal command submission and fence
    // lifetime while bypassing the hidden swap-chain Present path.  This is
    // useful for separating command/resource faults from driver behavior tied
    // to occluded windows during multi-instance stress runs.
    if (dx->offscreen) {
        DX12Submit();
        return;
    }
    DX12Compose();

    // If an async screenshot was requested, record a zero-wait DMA copy into a pooled readback slot.
    int32_t queuedSlot = -1;
    {
        std::lock_guard<std::mutex> lock(dx->readbackMutex);
        for (uint32_t i = 0; i < DX12State::cReadbackSlots; ++i) {
            if (dx->readbackPool[i].state == DX12State::ReadbackSlot::Queued) {
                queuedSlot = static_cast<int32_t>(i);
                break;
            }
        }
    }
    if (queuedSlot >= 0) {
        auto output = DX12GetOutputTexture();
        if (output && output.resource && output.resource->object) {
            auto& s = dx->readbackPool[queuedSlot];
            auto const desc = output.resource->desc;
            D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
            UINT numRows{};
            UINT64 rowSizeInBytes{}, totalBytes{};
            dx->device->GetCopyableFootprints(&desc, 0, 1, 0, &footprint, &numRows, &rowSizeInBytes, &totalBytes);
            if (!s.buffer || s.capacity < totalBytes) {
                s.buffer = Allocate(BufferDesc(totalBytes), D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
                s.capacity = totalBytes;
            }
            s.totalBytes = totalBytes;
            s.width = static_cast<UINT>(desc.Width);
            s.height = desc.Height;
            s.rowPitch = footprint.Footprint.RowPitch;
            s.hdr = dx->hdrActive && desc.Format == DXGI_FORMAT_R16G16B16A16_FLOAT;
            s.paperWhiteNits = dx->paperWhiteNits;

            UseResource(*output.resource, D3D12_RESOURCE_STATE_COPY_SOURCE);
            D3D12_TEXTURE_COPY_LOCATION src{};
            src.pResource = output.resource->object.Get();
            src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            src.SubresourceIndex = 0;
            D3D12_TEXTURE_COPY_LOCATION dst{};
            dst.pResource = s.buffer.Get();
            dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            dst.PlacedFootprint = footprint;
            Commands()->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
            UseResource(*output.resource, D3D12_RESOURCE_STATE_PRESENT);
        } else {
            std::lock_guard<std::mutex> lock(dx->readbackMutex);
            dx->readbackPool[queuedSlot].state = DX12State::ReadbackSlot::Free;
            queuedSlot = -1;
        }
    }

    Execute();
    auto flags = !dx->vsync && dx->tearingSupported ? DXGI_PRESENT_ALLOW_TEARING : 0;
    auto hr = dx->swapChain->Present(dx->vsync ? 1 : 0, flags);
    // Include presentation in the fence used by shutdown and ResizeBuffers.
    Retire();
    if (queuedSlot >= 0) {
        std::lock_guard<std::mutex> lock(dx->readbackMutex);
        auto& s = dx->readbackPool[queuedSlot];
        s.fence = dx->serial - 1;
        s.state = DX12State::ReadbackSlot::InFlight;
    }
    CheckDX(hr, "Present");
}

HRESULT DX12Shutdown() noexcept {
    if (!dx) return S_OK;
    auto reason = dx->device ? dx->device->GetDeviceRemovedReason() : S_OK;
    if (dx->device && SUCCEEDED(reason)) {
        try {
            DX12WaitIdle();
        } catch (...) {
            XX_LOG_ERROR("DX12 shutdown failed to drain queue");
        }
        reason = dx->device->GetDeviceRemovedReason();
    }
    if (FAILED(reason)) {
        try {
            auto report = std::format("DX12 device reason=0x{:08X} pid={}", UINT(reason), GetCurrentProcessId());
            AppendDredReport(report);
            XX_LOG_ERROR(report);
            if (dx->onDeviceDiagnostic) dx->onDeviceDiagnostic(report);
        } catch (...) {
            XX_LOG_ERROR("DX12 device loss reporting failed");
        }
    }
    delete dx;
    dx = nullptr;
    return reason;
}

// --- Texture / framebuffer helpers ---
namespace {

    D3D12_FILTER ToFilter(TextureFilter filter) {
        switch (filter) {
        case TextureFilter::Nearest: return D3D12_FILTER_MIN_MAG_MIP_POINT;
        case TextureFilter::Linear: return D3D12_FILTER_MIN_MAG_MIP_LINEAR;
        default: throw std::format("Unsupported texture filter: {}", static_cast<uint8_t>(filter));
        }
    }

    D3D12_TEXTURE_ADDRESS_MODE ToAddress(TextureWrap mode) {
        switch (mode) {
        case TextureWrap::Repeat: return D3D12_TEXTURE_ADDRESS_MODE_WRAP;
        case TextureWrap::Clamp: return D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        default: throw std::format("Unsupported texture address mode: {}", static_cast<uint8_t>(mode));
        }
    }

    void CreateSampler(Texture& texture, TextureFilter minFilter, TextureFilter magFilter, TextureWrap sWrap, TextureWrap tWrap) {
        auto& desc = texture.sampler;
        desc.Filter = ToFilter(minFilter);
        if (magFilter != minFilter) {
            ToFilter(magFilter);
            desc.Filter = minFilter == TextureFilter::Nearest ? D3D12_FILTER_MIN_POINT_MAG_LINEAR_MIP_POINT
                                                              : D3D12_FILTER_MIN_LINEAR_MAG_POINT_MIP_LINEAR;
        }
        desc.AddressU = ToAddress(sWrap);
        desc.AddressV = ToAddress(tWrap);
        desc.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
        desc.MipLODBias = 0;
        desc.MaxAnisotropy = 1;
        desc.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
        desc.MinLOD = 0;
        desc.MaxLOD = D3D12_FLOAT32_MAX;
    }

    void CreateTexture(Texture& out, int width, int height, DXGI_FORMAT format,
        void const* data, UINT rowPitch, bool renderTarget, UINT mipLevels = 1) {
        if (width <= 0 || height <= 0) throw std::string("Invalid texture dimensions");
        out.texture.Init(width, height, format, renderTarget, 1, {}, mipLevels);
        if (data) out.texture.Upload(data, rowPitch, 0);
        out.size = { static_cast<float>(width), static_cast<float>(height) };
        CreateSampler(out, TextureFilter::Nearest, TextureFilter::Nearest, TextureWrap::Clamp, TextureWrap::Clamp);
    }

}

void Texture::Make(XY size_, bool /*hasAlpha*/) {
    assert(!texture);
    CreateTexture(*this, static_cast<int>(size_.x), static_cast<int>(size_.y),
        DXGI_FORMAT_R8G8B8A8_UNORM, nullptr, 0, true);
    size = size_;
}

void Texture::SetParm(TextureFilter minFilter, TextureFilter magFilter, TextureWrap sWrap, TextureWrap tWrap) {
    CreateSampler(*this, minFilter, magFilter, sWrap, tWrap);
    bindlessPage = 0;
}

void Texture::SetParm(TextureFilter minmagFilter, TextureWrap stWrap) {
    SetParm(minmagFilter, minmagFilter, stWrap, stWrap);
}

void Texture::TryGenerateMipmap(UINT levels) {
    if (!dx || !texture || texture.resource == dx->target.resource) return;
    auto d = texture.GetDesc();
    if (d.SampleDesc.Count != 1 || (d.Format != DXGI_FORMAT_R8_UNORM && d.Format != DXGI_FORMAT_R8G8B8A8_UNORM
        && d.Format != DXGI_FORMAT_R16G16B16A16_FLOAT)) return;
    levels = std::min(levels, UINT(std::bit_width(std::max(UINT(d.Width), d.Height))));
    if (levels <= 1) return;

    // Flush before changing descriptor heaps or replacing a sampled allocation.
    if (auto g = GameBase::instance) g->ShaderEnd();
    auto& pipeline = dx->mipmap;
    if (!pipeline.impl) {
        pipeline.Init(g_shader_compositor_vs, g_shader_mipmap_ps, { DX12Binding::Texture(0) });
    }
    auto list = Commands();
    auto& page = BindHeaps(levels - 1);
    GraphicsState state{};
    state.format = d.Format;
    state.samples = 1;
    state.blend = MakeBlendDesc({ BlendFactor::One, BlendFactor::Zero, BlendOp::Add });
    pipeline.impl->BindState(list, state);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // Keep aliases (e.g. FrameBuffer::fb.view) attached to the same tracked resource.
    // UseResource keeps the previous allocation alive until this submission retires.
    auto& resource = *texture.resource;
    if (d.MipLevels != levels || !(d.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) {
        DX12Texture chain;
        chain.Init(UINT(d.Width), d.Height, d.Format, true, 1, {}, levels);
        D3D12_TEXTURE_COPY_LOCATION src{ UseResource(resource, D3D12_RESOURCE_STATE_COPY_SOURCE) };
        D3D12_TEXTURE_COPY_LOCATION dst{ UseResource(*chain.resource, D3D12_RESOURCE_STATE_COPY_DEST) };
        list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
        resource = std::move(*chain.resource);
    }
    bindlessPage = 0;
    bindless = {};
    auto object = UseResource(resource, D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE);
    // Each pass samples only the previous mip. Restore the destination immediately
    // so that the whole-resource state tracker remains valid between passes.
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = d.Format;
    srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
    srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
    srv.Texture2D.MipLevels = 1;
    D3D12_RENDER_TARGET_VIEW_DESC rtv{};
    rtv.Format = d.Format;
    rtv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
    auto target = dx->rtv->GetCPUDescriptorHandleForHeapStart();
    dx->targetDirty = true; // The next graphics draw restores target, viewport and scissor.
    for (UINT i = 1; i < levels; ++i) {
        auto offset = page.used++ * dx->viewStep;
        auto cpu = page.views->GetCPUDescriptorHandleForHeapStart();
        auto gpu = page.views->GetGPUDescriptorHandleForHeapStart();
        cpu.ptr += offset;
        gpu.ptr += offset;
        srv.Texture2D.MostDetailedMip = i - 1;
        dx->device->CreateShaderResourceView(object, &srv, cpu);
        list->SetGraphicsRootDescriptorTable(0, gpu);

        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Transition = { object, i, resource.state, D3D12_RESOURCE_STATE_RENDER_TARGET };
        list->ResourceBarrier(1, &barrier);
        rtv.Texture2D.MipSlice = i;
        dx->device->CreateRenderTargetView(object, &rtv, target);
        list->OMSetRenderTargets(1, &target, FALSE, nullptr);
        auto w = std::max(1u, UINT(d.Width) >> i), h = std::max(1u, d.Height >> i);
        D3D12_VIEWPORT viewport{ 0, 0, float(w), float(h), 0, 1 };
        D3D12_RECT rect{ 0, 0, LONG(w), LONG(h) };
        list->RSSetViewports(1, &viewport);
        list->RSSetScissorRects(1, &rect);
        list->DrawInstanced(3, 1, 0, 0);
        std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
        list->ResourceBarrier(1, &barrier);
    }
}

Texture LoadTexture(void* data, int width, int height, TextureFormat colorFormat, uint32_t mipLevels) {
    constexpr int maxDimension = D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION;
    if (width <= 0 || height <= 0 || width > maxDimension || height > maxDimension) throw std::string("Invalid texture dimensions");
    Texture texture;
    if (!data) {
        texture.Make({ static_cast<float>(width), static_cast<float>(height) }, true);
        return texture;
    }
    auto levels = std::clamp(mipLevels, 1u, UINT(std::bit_width(UINT(std::max(width, height)))));
    auto upload = [&](DXGI_FORMAT format, void const* pixels, UINT pitch) {
        CreateTexture(texture, width, height, format, pixels, pitch, levels > 1, levels);
        if (levels > 1) texture.TryGenerateMipmap(levels);
    };
    if (colorFormat == TextureFormat::R8) {
        upload(DXGI_FORMAT_R8_UNORM, data, width);
        return texture;
    }
    std::vector<uint8_t> rgba;
    auto src = static_cast<uint8_t const*>(data);
    if (colorFormat == TextureFormat::RGB8) {
        rgba.resize(size_t(width) * height * 4);
        for (int i = 0; i < width * height; ++i) {
            rgba[i * 4 + 0] = src[i * 3 + 0];
            rgba[i * 4 + 1] = src[i * 3 + 1];
            rgba[i * 4 + 2] = src[i * 3 + 2];
            rgba[i * 4 + 3] = 255;
        }
        src = rgba.data();
    } else if (colorFormat != TextureFormat::RGBA8) {
        throw std::string("Unsupported pixel source format");
    }
    upload(DXGI_FORMAT_R8G8B8A8_UNORM, src, width * 4);
    return texture;
}

Texture LoadTexture(void* buf_, size_t len_, bool pngAutoPremultiplyAlpha_) {
    if (!buf_ || len_ < 4) throw std::string("Image data is too short");
    if (len_ > UINT_MAX) throw std::string("Image data is too large");
    std::string_view buf(static_cast<char const*>(buf_), len_);

    bool isPng = buf.starts_with("\x89\x50\x4e\x47\x0d\x0a\x1a\x0a"sv);
    bool isJpg = buf.starts_with("\xFF\xD8"sv);
    if (isPng || isJpg) {
        HRESULT comHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(comHr) && comHr != RPC_E_CHANGED_MODE) {
            throw std::format("CoInitializeEx failed: 0x{:08X}", static_cast<uint32_t>(comHr));
        }

        Microsoft::WRL::ComPtr<IWICImagingFactory> factory;
        CheckDX(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&factory)), "Create WIC imaging factory");

        Microsoft::WRL::ComPtr<IWICStream> stream;
        CheckDX(factory->CreateStream(&stream), "Create WIC stream");
        CheckDX(stream->InitializeFromMemory(static_cast<BYTE*>(buf_), static_cast<DWORD>(len_)),
            "Initialize WIC stream from memory");

        Microsoft::WRL::ComPtr<IWICBitmapDecoder> decoder;
        CheckDX(factory->CreateDecoderFromStream(stream.Get(), nullptr,
            WICDecodeMetadataCacheOnLoad, &decoder), "Create WIC decoder");

        Microsoft::WRL::ComPtr<IWICBitmapFrameDecode> frame;
        CheckDX(decoder->GetFrame(0, &frame), "Get WIC frame");

        UINT width{}, height{};
        CheckDX(frame->GetSize(&width, &height), "Get WIC frame size");
        constexpr UINT maxDimension = D3D12_REQ_TEXTURE2D_U_OR_V_DIMENSION;
        if (!width || !height || width > maxDimension || height > maxDimension) {
            throw std::string("Invalid texture dimensions");
        }

        WICPixelFormatGUID const dstFormat = (isPng && pngAutoPremultiplyAlpha_)
            ? GUID_WICPixelFormat32bppPRGBA
            : GUID_WICPixelFormat32bppRGBA;

        Microsoft::WRL::ComPtr<IWICFormatConverter> converter;
        CheckDX(factory->CreateFormatConverter(&converter), "Create WIC format converter");
        CheckDX(converter->Initialize(frame.Get(), dstFormat,
            WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom),
            "Initialize WIC format converter");

        UINT rowPitch = width * 4;
        std::vector<uint8_t> pixels(static_cast<size_t>(rowPitch) * height);
        CheckDX(converter->CopyPixels(nullptr, rowPitch,
            static_cast<UINT>(pixels.size()), pixels.data()), "Copy WIC pixels");

        Texture texture;
        CreateTexture(texture, static_cast<int>(width), static_cast<int>(height),
            DXGI_FORMAT_R8G8B8A8_UNORM, pixels.data(), rowPitch, false);
        return texture;
    }

    throw std::string("Unsupported image format");
}

Texture LoadTexture(Span data, bool pngAutoPremultiplyAlpha) {
    return LoadTexture(data.buf, data.len, pngAutoPremultiplyAlpha);
}

FrameBufferObj MakeFrameBuffer() {
    return {};
}

void BindFrameBufferTexture(FrameBufferObj& framebuffer, Texture& texture) {
    framebuffer.view = texture.texture;
    DX12BindRenderTarget(framebuffer.view);
}

void UnbindFrameBuffer() {
    DXBindBackBuffer();
}

void FrameBufferSaveTo(Data& target, Texture& texture, int x, int y, int width, int height) {
    if (!texture.texture || width <= 0 || height <= 0) return;
    auto desc = texture.texture.GetDesc();
    if (desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM || x < 0 || y < 0 ||
        uint64_t(x) + width > desc.Width || uint64_t(y) + height > desc.Height)
        throw std::string("Invalid RGBA8 framebuffer readback");
    target.Resize(size_t(width) * height * 4);
    texture.texture.Read(target.buf, width * 4, x, y, width, height);
}

VertTexture LoadVertTexture(void* data, int width, int height, int32_t numVerts, int32_t numFrames) {
    VertTexture texture;
    CreateTexture(texture, width, height, DXGI_FORMAT_R32G32B32A32_FLOAT, data, width * 16, false);
    texture.numVerts = numVerts;
    texture.numFrames = numFrames;
    return texture;
}

TiledTexture LoadTiledTexture(std::array<uint8_t, 2>* data, int width, int height, XYi mapSize) {
    TiledTexture texture;
    CreateTexture(texture, width, height, DXGI_FORMAT_R8G8_UINT, data, width * 2, false);
    texture.mapSize = mapSize;
    return texture;
}

TiledTexture LoadTiledTextureEx(uint16_t const* indices, int width, int height) {
    TiledTexture texture;
    CreateTexture(texture, width, height, DXGI_FORMAT_R16_UINT, indices, UINT(width) * 2, false);
    texture.mapSize = { width, height };
    return texture;
}
}
