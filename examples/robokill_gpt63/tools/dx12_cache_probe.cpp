// Keep one AMD device alive until the parent finishes checking the whole batch.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <cstdio>

int main() {
    using Microsoft::WRL::ComPtr;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    ComPtr<IDXGIFactory4> factory;
    if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)))) return 1;
    ComPtr<IDXGIAdapter1> adapter;
    DXGI_ADAPTER_DESC1 desc{};
    for (UINT i = 0; ; ++i) {
        if (FAILED(factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf()))) return 2;
        if (FAILED(adapter->GetDesc1(&desc))) return 3;
        if (desc.VendorId == 0x1002 && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) break;
    }

    // Never let a successful fallback to an integrated GPU mask a failed test.
    ComPtr<ID3D12Device> device;
    auto hr = D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device));
    std::printf("vendor=0x%04X device=0x%04X luid=%08X%08lX hr=0x%08lX\n",
                desc.VendorId, desc.DeviceId, UINT(desc.AdapterLuid.HighPart),
                desc.AdapterLuid.LowPart, static_cast<ULONG>(hr));
    std::fflush(stdout);
    if (FAILED(hr)) return 0; // The control group can legitimately run out of cache slots.
    if (std::getchar() == EOF) return 0;
    std::printf("0x%08lX\n", static_cast<ULONG>(device->GetDeviceRemovedReason()));
    std::fflush(stdout);
    std::getchar(); // All peers must still hold their devices during the status check.
}
