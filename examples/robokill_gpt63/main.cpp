#include "pch.h"
#include "game.h"
#include "crashlog.h"
#include <cwchar>
#include <utility>

#if defined(_WIN32)
#include <windows.h>
#endif

static void RecordDeviceFailure() {
    auto device = gg.diagnosticDevice ? gg.diagnosticDevice.Get() : xx::DX12GetDevice();
    if (!device || SUCCEEDED(device->GetDeviceRemovedReason())) return;
    // A successful recovery will eventually overwrite the 64 crash checkpoints.
    std::ofstream log(gg.saveRoot / "device-recovery.log", std::ios::app);
    auto record = [&](std::string const& detail) {
        RoboCrashCheckpoint(detail);
        log << "diagnostic pid=" << GetCurrentProcessId() << " tick=" << gg.gameTicks << ' ' << detail << '\n';
    };
    record(std::format("DX12 device reason=0x{:08X}", UINT(device->GetDeviceRemovedReason())));
    Microsoft::WRL::ComPtr<ID3D12DeviceRemovedExtendedData> dred;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&dred)))) return;
    D3D12_DRED_PAGE_FAULT_OUTPUT fault{};
    if (SUCCEEDED(dred->GetPageFaultAllocationOutput(&fault))) {
        record(std::format("DRED faultVA=0x{:X}",fault.PageFaultVA));
        auto recordAllocations = [&](D3D12_DRED_ALLOCATION_NODE const* node, char const* kind) {
            int count = 0;
            for (; node && count < 16; node = node->pNext, ++count) {
                auto name = node->ObjectNameA ? node->ObjectNameA : "unnamed";
                record(std::string("DRED ") + kind + " type="
                    + std::to_string(int(node->AllocationType)) + " name=" + name);
            }
        };
        recordAllocations(fault.pHeadExistingAllocationNode, "existing");
        recordAllocations(fault.pHeadRecentFreedAllocationNode, "freed");
    }
    D3D12_DRED_AUTO_BREADCRUMBS_OUTPUT history{};
    if (SUCCEEDED(dred->GetAutoBreadcrumbsOutput(&history))) {
        for (auto node=history.pHeadAutoBreadcrumbNode; node; node=node->pNext) {
            if (!node->pLastBreadcrumbValue || !node->pCommandHistory) continue;
            auto done=*node->pLastBreadcrumbValue;
            record(std::format("DRED completed={}/{} nextOp={}",done,node->BreadcrumbCount,
                done<node->BreadcrumbCount ? int(node->pCommandHistory[done]) : -1));
        }
    }
}

void Game::RecordRecovery(std::string_view event, HRESULT reason) const {
    auto entry = std::format("{} reason=0x{:08X} pid={} tick={} screen={} episode={} room={},{} player={},{} "
        "shield={} enemies={} bullets={} blocks={} drops={} credits={} gear={},{},{},{}",
        event,UINT(reason),GetCurrentProcessId(),gameTicks,int(screen),episode,roomX,roomY,player.x,player.y,
        shield,enemies.size(),bullets.size(),blocks.size(),drops.size(),credits,
        gear[0].id,gear[1].id,gear[2].id,gear[3].id);
    RoboCrashCheckpoint(entry);
    std::ofstream(saveRoot / "device-recovery.log", std::ios::app) << entry << '\n';
}

bool Game::OnDeviceLost(HRESULT reason) {
    ProbeStage("lost");
    RecordDeviceFailure();
    RecordRecovery("lost", reason);
    restoringGraphics = true;
    diagnosticDevice.Reset();
    assets = RoboAssets{};
    for (auto& tile : tiles) tile.base.tex.Reset();
    mapCells.clear();
    for (auto text : {&titleText, &subtitleText, &hudText, &helpText, &overlayText, &creditsText,
                      &acceptLabel, &cancelLabel, &saveErrorLabel}) *text = RoboText{};
    for (auto& text : labels) text = RoboText{};
    for (auto& text : slotLabels) text = RoboText{};
    for (auto& text : editLabels) text = RoboText{};
    for (auto& text : deleteLabels) text = RoboText{};
    return true;
}

// Test harness overrides apply after command-line options, including on device recovery.
static void ApplyGraphicsEnvironment(xx::DXOutputConfig& config) {
    auto readNumber = []<typename T>(wchar_t const* name, T& target, int base = 10) {
        wchar_t value[32]{};
        auto length = GetEnvironmentVariableW(name, value, std::size(value));
        if (!length || length >= std::size(value)) return;
        wchar_t* end{};
        auto number = std::wcstoll(value, &end, base);
        if (end == value + length && std::in_range<T>(number)) target = static_cast<T>(number);
    };
    readNumber(L"ROBOKILL_ADAPTER_INDEX", config.adapterIndex);
    readNumber(L"ROBOKILL_ADAPTER_VENDOR", config.adapterVendorId, 0);
    readNumber(L"ROBOKILL_DX12_INIT_RETRIES", config.initRetries);
    config.traceDraws = GetEnvironmentVariableW(L"ROBOKILL_DX12_TRACE", nullptr, 0) != 0;
    config.offscreen = GetEnvironmentVariableW(L"ROBOKILL_OFFSCREEN", nullptr, 0) != 0;
    if (GetEnvironmentVariableW(L"ROBOKILL_DRED", nullptr, 0)) {
        config.debugLayer = true;
        Microsoft::WRL::ComPtr<ID3D12DeviceRemovedExtendedDataSettings> settings;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&settings)))) {
            settings->SetAutoBreadcrumbsEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
            settings->SetPageFaultEnablement(D3D12_DRED_ENABLEMENT_FORCED_ON);
        }
    }
}

static int32_t RunApp(int argc, char** argv) {
    std::filesystem::path requestedLogPath;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string_view(argv[i]) == "--log-file") requestedLogPath = argv[i + 1];
    }
    xx::LogInit(requestedLogPath);
    struct LogLifetime {
        ~LogLifetime() { xx::LogShutdown(); }
    } logLifetime;
    RoboInstallCrashHandler();
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--headless") gg.headless = true;
        else if (arg == "--campaign-test") gg.campaignTest = true;
        else if (arg == "--verify-rooms") gg.verifyRooms = true;
        else if (arg == "--trace-input") gg.traceInput = true;
        else if (arg == "--log-file" && i + 1 < argc) ++i;
        else if (arg == "--autoplay-cheat") gg.autoplayCheat = true;
        else if (arg == "--startup-probe" && i + 1 < argc) gg.startupProbe = argv[++i];
        else if (arg == "--device-loss-after" && i + 1 < argc) gg.deviceLossAfter = std::atoi(argv[++i]);
        else if (arg == "--crash-test-after" && i + 1 < argc) gg.crashTestAfter = std::max(-1, std::atoi(argv[++i]));
        else if (arg == "--speed" && i + 1 < argc)
            gg.simulationSpeed = std::clamp(float(std::atof(argv[++i])), .1f, 100.f);
        else if (arg == "--enemy-density" && i + 1 < argc)
            gg.enemyDensity = std::clamp(float(std::atof(argv[++i])), .25f, 4.f);
        else if (arg == "--loadout" && i + 1 < argc)
            gg.requestedLoadout = argv[++i];
        else if (arg == "--instance" && i + 1 < argc)
            gg.testInstance = argv[++i];
        else if (arg == "--amd-cache" && i + 1 < argc) {
            auto mode = std::string_view(argv[++i]);
            if (mode == "isolated") gg.isolatedAmdCache = true;
        }
        else if (arg == "--shader-cache" && i + 1 < argc)
            gg.isolatedAmdCache = std::string_view(argv[++i]) == "isolated";
        else if (arg == "--adapter" && i + 1 < argc) {
            auto adapter = std::string_view(argv[++i]);
            if (adapter == "amd") gg.outputConfig.adapterVendorId = 0x1002;
            else if (adapter == "intel") gg.outputConfig.adapterVendorId = 0x8086;
        }
        else if (arg == "--adapter-index" && i + 1 < argc)
            gg.outputConfig.adapterIndex = std::max(-1, std::atoi(argv[++i]));
        else if (arg == "--seconds" && i + 1 < argc) gg.runSeconds = std::atof(argv[++i]);
        else if (arg == "--state" && i + 1 < argc) {
            auto state = std::string_view(argv[++i]);
            if (state == "game") gg.screen = RoboScreen::Game;
            else if (state == "story") gg.screen = RoboScreen::Story;
            else if (state == "help") gg.screen = RoboScreen::Help;
            else if (state == "credits") gg.screen = RoboScreen::Credits;
            else if (state == "map") gg.screen = RoboScreen::Map;
            else if (state == "inventory") gg.screen = RoboScreen::Inventory;
            else if (state == "paused") gg.screen = RoboScreen::Paused;
            else if (state == "saves" || state == "save_slots") gg.screen = RoboScreen::SaveSlots;
        }
        else if (arg == "--reset-save") gg.resetSaveRequested = true;
        else if (arg == "--episode" && i + 1 < argc) gg.requestedEpisode = std::clamp(std::atoi(argv[++i]), 0, 9);
        else if (arg == "--room" && i + 1 < argc) {
            std::string v = argv[++i]; auto p = v.find(',');
            if (p != std::string::npos) { gg.requestedRoomX = std::atoi(v.substr(0, p).c_str()); gg.requestedRoomY = std::atoi(v.substr(p + 1).c_str()); gg.requestedRoom = true; }
        }
        else if (arg == "--weapon" && i + 1 < argc) gg.requestedWeapon = std::clamp(std::atoi(argv[++i]) - 1, 0, 4);
        else if (arg == "--slot" && i + 1 < argc) gg.requestedSaveSlot = std::clamp(std::atoi(argv[++i]) - 1, 0, 4);
    }
    ApplyGraphicsEnvironment(gg.outputConfig);
    try {
        return gg.Run();
    } catch (std::string const& message) {
        // xx::ThrowLogged uses std::string for DX12 failures.
        RecordDeviceFailure();
        RoboCrashCheckpoint(message);
        throw;
    } catch (std::exception const& error) {
        RoboCrashCheckpoint(error.what());
        throw;
    }
}

#if defined(_WIN32)
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) { return xx::WinMainUtf8(RunApp); }
#else
int32_t main(int argc, char** argv) { return RunApp(argc, argv); }
#endif
