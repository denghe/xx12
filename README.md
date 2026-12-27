# xx12

**English** | [简体中文](README.zh-CN.md)

**A modern 2D game engine built for extreme performance and AI-assisted development (C++23 / DirectX 12 / Windows).**

`xx12` centers on **minimal, flat, transparent C++23 code**. It ships battle-tested, high-speed built-ins for the parts of 2D game development you would otherwise keep reinventing—keeping both hand-written low-level control and AI-generated code fast, reliable, and easy to review.

---

## Key Features

### 1. Extreme Rendering Performance (Measured)
- **DX12 Bindless + zero-copy direct upload writes**: `Shader_Quad` (`Shader_QuadData` is currently 32 bytes) writes straight into mapped GPU upload pages with per-texture `bindlessPage` caching and doubling batch capacity (`4096` → `200,000`), avoiding per-frame hash lookups and extra `memcpy`.
- **Native multi-threaded fill support**: Built-in `enkiTS` tuning constants (`cParallelThreshold = 20000`, `cMaxParallelWorkers = 6`) keep small batches free of wake-up overhead while saturating write-combining bandwidth at scale.
- **Offline Shader Model 6.0 compilation**: `dxc.exe` compiles HLSL into embedded DXIL byte arrays at build time—zero runtime shader stutter and no loose `.hlsl` files to deploy.
- **Measured benchmarks** (Release, VSync off, hidden Win32 desktop, `1280×800`, `sizeof(Shader_QuadData) = 32`):

| Workload | Legacy (Before) | Single-Threaded Direct Write | Multi-Threaded (`workers=6`) | Speedup |
|---|---:|---:|---:|---:|
| `100k` quads / 1 texture | `1319.1 FPS` (`0.758 ms`) | **`2213.3 FPS`** (`0.452 ms`) | — | **1.68×** |
| `100k` quads / 256 interleaved textures | `622.5 FPS` (`1.607 ms`) | **`2104.0 FPS`** (`0.475 ms`) | — | **3.38×** |
| `3M` quads (`3×3px`) / 1 texture | `47.6 FPS` (`21.005 ms`) | **`105.3 FPS`** | **`202.5 FPS`** (`submit 3.659 ms`) | **4.25×** |
| `3M` quads (`3×3px`) / 256 interleaved textures | `21.6 FPS` (`46.385 ms`) | **`97.0 FPS`** | **`205.0 FPS`** (`submit 3.607 ms`) | **9.49×** |

- **Text rendering**: Every baked glyph of the default system font repeated 100× (`401,600` glyph quads) renders through the `ui` tree via `xx::Label` in just **`drawCall = 3`** at **`940–986 FPS`** (raw `BMText::DrawCached()` hits **`1047–1071 FPS`**).

### 2. Designed for Fast, Reliable AI Code Generation
- **Flat, direct APIs with no black-box layers**: No mandatory ECS, reflection pipeline, or scripting VM. Core types (`Node`, `SceneBase`, `Shader_Quad`, `Label`, `Button`, `Window`, etc.) are compact and self-contained, minimizing context cost when reading or editing.
- **Explicit responsibilities (no hidden side effects)**:
  - `Draw()` only submits rendering commands and never mutates logical state or triggers relayout.
  - Callers explicitly invoke `FillTrans()` / `FillTransRecursive()` after layout changes—no implicit per-frame fallback syncs.
  - Static draw data is precomputed in `TransUpdate()` / `ApplyLayout()` / setters so `Draw()` stays a tight batch copy.
- **Batteries-included `SceneBase`**: Provides a built-in `ui` root, default `Draw()`, and `OnResize()` forwarding. Combined with `Node::screenAnchor` (9-grid anchoring with zero extra memory overhead), responsive UI scenes take only a few lines.
- **Automation-friendly verification**: Supports direct DX12 backbuffer capture and hidden Win32 desktop smoke testing without popping windows, stealing focus, or scraping the user's foreground screen.

### 3. Batteries Included (Stop Reinventing Wheels)
All third-party dependencies are vendored and statically integrated—no external package manager required:

| Area | Built-in Capability / Library |
|---|---|
| **Graphics & Window** | DX12-only (Bindless resources, HDR scRGB / SDR auto-switching, VSync control, GPU Timestamp queries), DirectXMath |
| **Fonts & UI** | Parallel DirectWrite `R8_UNORM` BMFont baking, cached `BMText` / `Label`, `Button` / `LabelButton` / `CheckBox` / `Slider` / `TextInput` / `DropDownList` / `ScrollView` / `LogView` / `ColorPicker` / `Window` / `TaskBar`, `S9` 9-slice |
| **Audio** | Native **XAudio2** + `ogg` / `opus` / `opusfile` |
| **Input** | Keyboard / mouse + **XInput / DirectInput** gamepads (embedded zstd-compressed `gamecontrollerdb`) |
| **Physics / Animation / Jobs** | **Box2D**, **Spine 3.8** (`spine-runtimes-cpp-38`), **enkiTS** task scheduler |
| **Storage & Compression** | **LMDB**, **zstd** (compression & decompression) |
| **Capture & Debugging** | **F8** captures the DX12 backbuffer (SDR sRGB PNG, HDR lossless JXR or PQ PNG, clipboard `CF_DIB`). **Ctrl+Shift+Tab** opens the in-game console. |
| **Build Speed** | CMake + Ninja + **Unity Build** + **PCH reuse** + automatic `sccache`/`ccache` detection |

### 4. Low-Level Flexibility
- Never locks you into the scene graph or UI stack—drop down directly to `Shader_Quad::Alloc()`, `MapInstances()` / `MapBufferData()`, custom HLSL SM 6.0 `DX12Pipeline`, or `DX12Compute` whenever you need full GPU control.
- `SceneBase`, `Node`, and UI controls expose simple virtual hooks and public fields for straightforward composition or overriding.

---

## Requirements

- **Windows 10 / 11** with a DirectX 12 / Shader Model 6.0 capable GPU
- **Visual Studio 2022 / 2026** (MSVC with C++23 support)
- **CLion** (optional, recommended IDE—open the repository root directly; Ninja + MSVC CMake profiles work out of the box)
- **CMake ≥ 3.25** and **Ninja** (recommended)
- **Windows SDK** (including `dxc.exe`)

---

## Quick Build

From an MSVC x64 developer prompt (or directly inside CLion):

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DXX12_BUILD_EXAMPLES=ON
cmake --build build -j 8
```

The regular root build includes every registered example, including `ai_startkit`. To build that target alone after configuration:

```powershell
cmake --build build --target ai_startkit -j 8
```

> Run these commands from an MSVC x64 Developer Prompt, or after loading `VsDevCmd.bat`. `XX12_BUILD_EXAMPLES=ON` is the default. When consuming `xx12` as a CMake subproject, link against `xx12::xx12`.

### MSVC environment check

Run CMake and Ninja from an MSVC x64 Developer Prompt or a Developer PowerShell for Visual Studio. A regular PowerShell can find `cl.exe` through `PATH` while still missing the MSVC and Windows SDK include paths. The usual symptom is:

```text
fatal error C1083: Cannot open include file: 'chrono': No such file or directory
```

Check the environment before building:

```powershell
$env:INCLUDE
Get-Command cl
```

`INCLUDE` should contain the MSVC `VC\Tools\MSVC\...\include` directory and Windows SDK include directories. From PowerShell, load the Visual Studio environment into the current session before running CMake. Adjust the Visual Studio version and edition in the path when needed:

```powershell
. "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DXX12_BUILD_EXAMPLES=ON
cmake --build build -j 8
```

If the build directory was configured with an incomplete toolchain environment, configure it again from the Developer Prompt or Developer PowerShell. CLion users should select an MSVC Visual Studio toolchain in the CMake profile and reload the profile after changing the toolchain.

CLion can use the checked-in CMake presets. Both profiles enable the examples, so `ai_startkit` is available in Debug as well as Release:

```powershell
cmake --preset debug
cmake --build --preset debug -j 8

cmake --preset release
cmake --build --preset release -j 8
```

The preset output directories are `cmake-build-debug` and `cmake-build-release`. For example, the Debug startkit executable is `cmake-build-debug/examples/ai_startkit/ai_startkit.exe`.

---

## AI startkit smoke test

`examples/ai_startkit` is the smallest compilable example for AI-generated games. It demonstrates `xx::List` with reverse `SwapRemoveAt`, `Shared` / `Weak` object ownership, an `XX_BEGIN` / `XX_YIELD_I` timeline, resource loading in `GfxInit()`, and a `Camera` that maps the 640×360 design view to the resized window while preserving its aspect ratio. A left click uses `Camera::ToLogicPos()` to move the leader in design coordinates, then `Camera::ToScreenPos()` draws the marker back in window pixels. It is registered through `examples/CMakeLists.txt`, so the normal root build compiles it automatically. The default run stays open until the window is closed or `Esc` is pressed. Pass `--seconds 2` for an automated run.

After a root build, run it on an isolated hidden Win32 desktop:

```powershell
python examples/zookeeper_ds/tools/run_hidden.py 15 build/ai_startkit.log `
    build/examples/ai_startkit/ai_startkit.exe --seconds 2
```

The runner must report `exit 0`. It creates a separate desktop, keeps the executable off the user's active desktop, and does not move the mouse or steal focus. An empty log is expected for the default startkit.

When using the Debug preset, use the corresponding preset output path:

```powershell
python examples/zookeeper_ds/tools/run_hidden.py 15 cmake-build-debug/ai_startkit.log `
    cmake-build-debug/examples/ai_startkit/ai_startkit.exe --seconds 2
```

The Release preset uses the same layout under `cmake-build-release`.

For an isolated standalone configuration, use:

```powershell
cmake -S examples/ai_startkit -B build/ai-startkit -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/ai-startkit --target ai_startkit -j 8
```

## Recommended automated verification

Run this sequence after a larger change. It builds the root examples, runs both the startkit and `hello` on isolated hidden Win32 desktops, then builds the logic test target:

```powershell
cmake -S . -B build/ai -G Ninja -DCMAKE_BUILD_TYPE=Release -DXX12_BUILD_EXAMPLES=ON -DXX12_BUILD_TOOLS=OFF
cmake --build build/ai -j 8

python examples/zookeeper_ds/tools/run_hidden.py 15 build/ai/startkit.log `
    build/ai/examples/ai_startkit/ai_startkit.exe --seconds 2
python examples/zookeeper_ds/tools/run_hidden.py 15 build/ai/hello.log `
    build/ai/examples/hello/hello.exe --seconds 2

cmake --build build/ai --target zookeeper_tests -j 8
build/ai/examples/zookeeper_gpt63/zookeeper_tests.exe
```

The hidden runner should print `exit 0` for each GUI executable. It uses an isolated desktop and does not pop up a window on the user's active desktop, steal focus, or move the mouse.

## Examples & Benchmarks

When creating an AMD device, xx12 reserves a separate shader cache directory for each concurrent instance by default. It reuses idle directories under `%LOCALAPPDATA%\xx12` using an exclusive file lock. An existing `AMD_SHADER_DISK_CACHE_PATH` takes precedence. This is skipped under Wine/Proton (e.g. Steam Deck), where vkd3d-proton manages shader caching. Set `outputConfig.isolateAmdShaderCache = false` to leave cache selection to the driver.

Run `build\examples\hello\hello.exe`:

| Flag | Description |
|---|---|
| *(none)* | Launch the main menu (UI basic controls, views, windows, BMText/Label stress test) |
| `--seconds <N>` | Run for `N` seconds and exit automatically (useful for smoke tests) |
| `--bench` | `100,000` quad benchmark (1 texture vs 256 interleaved textures) |
| `--bench3m` | `3,000,000` (`3×3px`) quad benchmark |
| `--bench3m-mt` | `3,000,000` quad single-threaded vs `enkiTS` multi-threaded upload fill (capped at `6` workers) |
| `--bench-crossover` | Measure the 1T vs multi-threaded fill crossover from `1k` to `3M` quads |
| `--bench-threads <N>` | Override total thread count for `--bench-crossover` / `--bench3m-mt` |
| `--bmtext-bench` | Stress test drawing every baked glyph × 100 via `ui` `xx::Label` batching |

### Default Shortcuts
The examples start with HDR set to `Auto`, VSync off, no frame cap and the status overlay hidden. Explicit launch options can override these defaults.

- **`F7`** toggles VSync independently of the frame cap.
- **`F8`** saves the DX12 backbuffer beside the executable (`.jxr` in HDR, `.png` in SDR) and copies an SDR image to the clipboard.
- **`F9`** shows or hides render FPS, active HDR, VSync and the frame cap in the top-left corner (refreshed every 0.25 seconds).
- **`F10`** toggles the render cap between unlimited and 120 FPS. If a custom cap was active, it restores that rate.
- **`F11`** switches the game between HDR and SDR. The game uses SDR when HDR is unavailable. The Windows display setting stays unchanged.
- **`Ctrl+Shift+Tab`**: Toggle the in-game console.
- **`Esc`**: Return to the main menu / exit from the main menu.

Set `GameBase::defaultVSyncKey`, `defaultCaptureKey`, `defaultFPSKey`, `defaultFrameLimitKey` or `defaultHDRKey` to rebind the corresponding shortcut. A value of `0` disables it. `GameBase::captureCopyToClipboard` (default `true`) controls whether the `F8` screenshot is also copied to the clipboard; set it to `false` to save files only.

---

## Repository Layout

```text
xx12/
├── src/                # Engine source (DX12, shaders, UI, BMFont/BMText, audio, gamepad, capture)
│   └── shaders/        # HLSL shaders compiled offline to SM 6.0 (DXIL)
├── examples/hello/     # Interactive demos and benchmark scenes
├── examples/ai_startkit/ # Minimal AI-oriented compilable startkit
├── AGENTS.md           # Engine conventions and AI collaboration guidelines
├── CMakeLists.txt      # Root build script (Unity Build / PCH / DXC / vendored deps)
└── LICENSE             # MITNC-1.0
```

---

## License

Licensed under the **MIT + NO CLAUDE License (`MITNC-1.0`)**. See [LICENSE](LICENSE) for details.
