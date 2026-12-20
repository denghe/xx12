# xx12

[English](README.md) | **简体中文**

**面向极致性能与 AI 协作开发的现代化 2D 游戏引擎（C++23 / DirectX 12 / Windows）。**

`xx12` 以**极简、扁平、高透明度的 C++23 代码结构**为核心，把 2D 游戏开发最常用、最容易反复造轮子的基础设施直接内建并打磨到极速，既适合手写精细控制，也特别方便 AI 稳定、高效地生成与重构代码。

---

## 核心特色

### 1. 极致渲染性能（实测数据）
- **DX12 Bindless + 零拷贝直写 Upload 内存**：`Shader_Quad`（48B 实例数据）直接写入映射后的 GPU 上传页，结合每纹理 `bindlessPage` 缓存与按需倍增批次容量（`4096` → `200,000`），避免逐帧哈希查表与多余 `memcpy`。
- **原生多线程并行填充支持**：内置基于 `enkiTS` 的推荐拐点常数（`cParallelThreshold = 20000`、`cMaxParallelWorkers = 6`），小批量零唤醒开销，大批量跑满 WC 写带宽。
- **离线 Shader Model 6.0 编译**：构建期通过 `dxc.exe` 离线编译为 DXIL 字节数组嵌入可执行文件，运行时零 Shader 编译卡顿、零外部 `.hlsl` 文件依赖。
- **实测基准**（Release、关闭 VSync、隐藏 Win32 桌面、`1280×800`、`sizeof(Shader_QuadData) = 48`）：

| 测试场景 | 优化前（旧实现） | 当前单线程直写 | 多线程并行 (`workers=6`) | 提升 |
|---|---:|---:|---:|---:|
| `100k` Quad / 1 纹理 | `1319.1 FPS` (`0.758 ms`) | **`2213.3 FPS`** (`0.452 ms`) | — | **1.68×** |
| `100k` Quad / 256 纹理交错 | `622.5 FPS` (`1.607 ms`) | **`2104.0 FPS`** (`0.475 ms`) | — | **3.38×** |
| `3M` Quad (`3×3px`) / 1 纹理 | `47.6 FPS` (`21.005 ms`) | **`105.3 FPS`** | **`202.5 FPS`** (`submit 3.659 ms`) | **4.25×** |
| `3M` Quad (`3×3px`) / 256 纹理交错 | `21.6 FPS` (`46.385 ms`) | **`97.0 FPS`** | **`205.0 FPS`** (`submit 3.607 ms`) | **9.49×** |

- **文本渲染实测**：系统默认字体全部已烘焙字形 × 100 遍（`401,600` 个字形 Quad），通过 `ui` 走 `xx::Label` 合批渲染仅需 **`drawCall = 3`**，稳定 **`940 ~ 986 FPS`**；裸 `BMText::DrawCached()` 达 **`1047 ~ 1071 FPS`**。

### 2. 专为 AI 高效、稳定生成代码而设计
- **扁平直接的 API，无多层黑盒抽象**：没有复杂的 ECS/反射/脚本虚拟机约束，核心类型（`Node`、`SceneBase`、`Shader_Quad`、`Label`、`Button`、`Window` 等）职责清晰、文件紧凑，AI 阅读与修改的上下文成本极低。
- **明确的职责边界（零隐式副作用）**：
  - `Draw()` 只提交渲染指令，严禁修改逻辑状态或触发重排；
  - 修改布局属性后显式调用 `FillTrans()` / `FillTransRecursive()`，拒绝每帧兜底同步；
  - 静态绘制数据在 `TransUpdate()` / `ApplyLayout()` / Setter 中预计算缓存，`Draw()` 只做极轻量的批拷贝。
- **SceneBase 开箱即用**：内置 `ui` 根节点、默认 `Draw()` 与 `OnResize()` 转发，结合 `Node::screenAnchor` 九宫格屏幕锚点（零额外内存开销），几行代码即可完成自适应缩放的完整 UI 场景。
- **安全可自动化的测试规范**：内置无前台弹窗、不抢焦点的 Backbuffer 截图与隐藏 Win32 桌面验证工作流，AI 可以安全地进行编译 + 冒烟 + 性能回归测试。

### 3. 开箱即用，减少冗余造轮子
全部第三方依赖均为仓库内源码静态集成，无需包管理器联网：

| 领域 | 内建能力 / 集成库 |
|---|---|
| **图形与窗口** | 纯 DirectX 12（Bindless 资源、HDR scRGB / SDR 自动切换、VSync 控制、GPU Timestamp 查询）、DirectXMath |
| **字体与 UI** | DirectWrite 并行烘焙 `R8_UNORM` BMFont、预缓存 `BMText` / `Label`、`Button` / `LabelButton` / `CheckBox` / `Slider` / `TextInput` / `DropDownList` / `ScrollView` / `LogView` / `ColorPicker` / `Window` / `TaskBar`、`S9` 九宫格 |
| **音频** | 原生 **XAudio2** + `ogg` / `opus` / `opusfile` |
| **输入** | 键盘 / 鼠标 + **XInput / DirectInput** 手柄（内置 zstd 压缩的 `gamecontrollerdb`） |
| **物理 / 动画 / 并发** | **Box2D**、**Spine 3.8**（`spine-runtimes-cpp-38`）、**enkiTS** 任务调度器 |
| **存储与压缩** | **LMDB**、**zstd**（压缩/解压缩） |
| **截图与调试** | **Backbuffer 直读截图**（`xx_capture.{h,cpp}`：SDR `sRGB PNG`、HDR `BT.2020 + ST 2084 PQ` PNG / 无损 `.jxr`、剪贴板 `CF_DIB`），默认快捷键 **`F12`**（`GameBase::defaultCaptureKey`，设为 `0` 可禁用）；内建调试控制台（默认 **`Ctrl+Shift+Tab`**） |
| **构建速度** | CMake + Ninja + **Unity Build** + **PCH 复用** + 自动启用 `sccache`/`ccache` |

### 4. 足够的底层灵活度
- 不强迫使用固定场景图或 UI 系统——你可以直接调用 `Shader_Quad::Alloc()` / `MapInstances()` / `MapBufferData()`、自定义 HLSL SM 6.0 `DX12Pipeline` 或 `DX12Compute` 编写纯 GPU 逻辑。
- `SceneBase`、`Node` 与各类 UI 控件均采用简洁的虚函数与成员字段设计，既能组合复用，也能按需覆写或绕过。

---

## 环境要求

- **Windows 10 / 11**（支持 DirectX 12 / Shader Model 6.0 的显卡）
- **Visual Studio 2022 / 2026**（MSVC，支持 C++23）
- **CLion**（可选，推荐 IDE——直接打开仓库根目录即可使用 Ninja + MSVC CMake 配置）
- **CMake ≥ 3.25** 与 **Ninja**（推荐）
- **Windows SDK**（含 `dxc.exe`）

---

## 快速构建

在 MSVC x64 开发环境中执行（或直接在 CLion 中构建）：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target hello
```

> 默认 `XX12_BUILD_EXAMPLES=ON`。如果作为子项目引入，只需链接静态库目标 `xx12::xx12`。

---

## 示例与压测命令

构建完成后，运行 `build\examples\hello\hello.exe`：

| 参数 | 说明 |
|---|---|
| *(无参数)* | 进入示例主菜单（UI 基础控件、视图控件、窗口系统、BMText/Label 压测） |
| `--seconds <N>` | 自动运行 `N` 秒后退出（适合自动化冒烟测试） |
| `--bench` | `100,000` 个 Quad 压测（1 纹理 vs 256 纹理交错） |
| `--bench3m` | `3,000,000` 个 `3×3px` Quad 压测 |
| `--bench3m-mt` | `3,000,000` 个 Quad 单线程 vs `enkiTS` 多线程直写对比（默认 worker 上限 `6`） |
| `--bench-crossover` | 测量不同规模（`1k` ~ `3M`）下单线程与多线程填充的拐点 |
| `--bench-threads <N>` | 配合 `--bench-crossover` / `--bench3m-mt` 指定总线程数 |
| `--bmtext-bench` | 系统字体全部已烘焙字形 × 100 遍的 `Label` 合批压测 |

### 常用默认快捷键
- **`F12`**：截取当前 DX12 Backbuffer 并保存到 EXE 同目录（HDR 存 `.jxr`，SDR 存 `.png`；避开 Win11 `PrtSc` 截图工具冲突）。
- **`Ctrl+Shift+Tab`**：显示 / 隐藏内建控制台。
- **`Esc`**：返回主菜单 / 在主菜单退出。

---

## 目录概览

```text
xx12/
├── src/                # 引擎核心源码（DX12、Shader、UI、BMFont/BMText、音频、手柄、截图等）
│   └── shaders/        # 离线编译为 SM 6.0 (DXIL) 的 HLSL 着色器
├── examples/hello/     # 交互示例与性能压测场景
├── AGENTS.md           # 引擎开发与 AI 协作约定
├── CMakeLists.txt      # 根构建脚本（Unity Build / PCH / DXC / 依赖集成）
└── LICENSE             # MITNC-1.0
```

---

## 许可证

本项目采用 **MIT + NO CLAUDE License (`MITNC-1.0`)**，详情见 [LICENSE](LICENSE)。
