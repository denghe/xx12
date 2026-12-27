# xx12

[English](README.md) | **简体中文**

**面向极致性能与 AI 协作开发的现代化 2D 游戏引擎（C++23 / DirectX 12 / Windows）。**

`xx12` 以**极简、扁平、高透明度的 C++23 代码结构**为核心，把 2D 游戏开发最常用、最容易反复造轮子的基础设施直接内建并打磨到极速，既适合手写精细控制，也特别方便 AI 稳定、高效地生成与重构代码。

---

## 核心特色

### 1. 极致渲染性能（实测数据）
- **DX12 Bindless + 零拷贝直写 Upload 内存**：`Shader_Quad`（当前 `Shader_QuadData` 为 32B）直接写入映射后的 GPU 上传页，结合每纹理 `bindlessPage` 缓存与按需倍增批次容量（`4096` → `200,000`），避免逐帧哈希查表与多余 `memcpy`。
- **原生多线程并行填充支持**：内置基于 `enkiTS` 的推荐拐点常数（`cParallelThreshold = 20000`、`cMaxParallelWorkers = 6`），小批量零唤醒开销，大批量跑满 WC 写带宽。
- **离线 Shader Model 6.0 编译**：构建期通过 `dxc.exe` 离线编译为 DXIL 字节数组嵌入可执行文件，运行时零 Shader 编译卡顿、零外部 `.hlsl` 文件依赖。
- **实测基准**（Release、关闭 VSync、隐藏 Win32 桌面、`1280×800`、`sizeof(Shader_QuadData) = 32`）：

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
| **截图与调试** | **F8** 直读 DX12 后缓冲区截图（SDR sRGB PNG、HDR 无损 JXR 或 PQ PNG、剪贴板 `CF_DIB`）。**Ctrl+Shift+Tab** 打开内建控制台。 |
| **构建速度** | CMake + Ninja + **Unity Build** + **PCH 复用** + 自动启用 `sccache`/`ccache` |

### 4. 足够的底层灵活度
- 不强迫使用固定场景图或 UI 系统——你可以直接调用 `Shader_Quad::Alloc()` / `MapInstances()` / `MapBufferData()`、自定义 HLSL SM 6.0 `DX12Pipeline` 或 `DX12Compute` 编写纯 GPU 逻辑。
- `SceneBase`、`Node` 与各类 UI 控件均采用简洁的虚函数与成员字段设计，既能组合复用，也能按需覆写或绕过。

---

## 面向 AI 的定位

xx12 的主要使用者是能够读写 C++ 的 AI。人类开发者负责提出需求、检查结果和决定架构，AI 负责生成游戏逻辑、UI、资源接入和迭代修改。xx12 因此优先保证代码生成的**可理解性、可编译性、稳定性和默认性能**。

xx12 不追求成为 Unity 或 Godot 那样的编辑器产品。场景编辑器、Inspector、可视化资源数据库和脚本 VM 不属于当前核心目标。项目的主要载体是源码、CMake、资源文件和可自动运行的测试。

### AI 应该优先掌握的 12 个类型

| 类型 | 主要用途 | AI 读取顺序 |
|---|---|---:|
| `GameBase` | 窗口、主循环、输入、渲染器、音频和全局 UI | 1 |
| `GameBaseEx` | 场景持有和延迟切换 | 2 |
| `SceneBase` | 一个游戏场景的 `Init / Update / Draw` 基础结构 | 3 |
| `Node` | UI 树、变换、可见性、层级和事件 | 4 |
| `Texture` | GPU 纹理、采样器和 mipmap | 5 |
| `Frame` | 纹理图集中的一个精灵区域和锚点 | 6 |
| `Shader_Quad` | 普通 2D 精灵、颜色、旋转和批量绘制 | 7 |
| `BMText` / `Label` | 位图字体和 UI 文本 | 8 |
| `Button` / `TextInput` | 常用交互控件 | 9 |
| `ScrollView` / `LogView` | 裁剪、滚动和虚拟化列表 | 10 |
| `FrameBuffer` | 离屏绘制、后处理和像素回读 | 11 |
| `Grid2dAABB` / `Grid2dCircle` | 2D 空间查询 | 12 |

其他类型可以在需要时再查阅。AI 不必一开始读取整个 `src/` 目录。

### 最小场景模板

UI 场景只需要初始化 `ui`。`SceneBase` 已经提供默认的 `Draw()`，会自动绘制整个 UI 树。

```cpp
// scene_main.h
#include "pch.h"

struct SceneMain : xx::SceneBase {
    void Init();
};

// scene_main.cpp
#include "pch.h"
#include "scene_main.h"

void SceneMain::Init() {
    ui.Emplace()->InitRoot();
    auto& title = *ui->Make<xx::Label>();
    title.Init(1, { 40, 30 }, 0, 32).SetText("Hello");
}
```

需要游戏逻辑时，只覆写 `Update()`。只有绕过 UI 树、直接提交精灵或自定义绘制顺序时，才需要覆写 `Draw()`。完整参考是 `examples/hello/scene_menu.h/.cpp`。

推荐的游戏入口继承 `GameBaseEx`，在 `Init()` 设置窗口和设计分辨率，在 `GfxInit()` 加载游戏资源，在 `Update()` 切换和更新场景。`SwitchScene<T>()` 会把场景切换放入延迟队列，避免在当前遍历中销毁正在使用的 UI。

### AI 生成代码的硬性约定

#### `Draw()` 只负责提交绘制

`Draw()` 可以调用 `Quad().Draw()`、`Quad().Alloc()`、`Label::DrawCached()`、子节点的 `Draw()` 和裁剪辅助函数。它不应该：

- 修改位置、尺寸、缩放、颜色、可见性、Z 值或逻辑数组。
- 调用 `FillTrans()`、`FillTransRecursive()`、`ApplyLayout()` 或刷新文本。
- 创建、删除、排序或回收游戏对象。
- 推进计时器、随机数、动画状态或输入状态。

游戏状态放在 `Update()`。布局和绘制缓存放在 setter、`ApplyLayout()` 或 `TransUpdate()`。这样即使低帧率跳过绘制、只跑逻辑测试或重复调用绘制，逻辑结果仍然一致。

#### 修改布局后显式同步

修改以下字段后，必须在绘制前同步变换：

```cpp
node->position = { 100, 80 };
node->size = { 320, 64 };
node->scale = { 2, 2 };
node->FillTrans();                 // 只有当前节点变化
node->FillTransRecursive();       // 子节点也依赖新变换
```

推荐优先使用已经存在的 setter 或控件方法。直接修改裁剪视图内部节点的 `z`、`visible` 或 `culled` 后，调用 `InvalidateViewDrawList()`，再调用 `UpdateUILayout()`。普通滚动、增删节点和布局回调会自动标记缓存。

#### 所有权和容器

- `Shared<T>` 是拥有对象的引用，`Weak<T>` 用于不拥有对象的观察引用。
- `Weak<T>::Lock()` 用于在回调中暂时保持对象存活，`TryGetPointer()` 只适合不需要延长生命周期的即时检查。
- `Node::Make<T>()` 返回 `Shared<T>&`，这个引用可能在后续向同一个 `children` 列表添加节点时失效。需要长期保存时复制 `Shared<T>` 或保存 `Weak<T>`，不要跨越后续 `Make()` 调用持有返回引用。
- `List<T>` 是高性能的 move-only 容器，不能按 `std::vector` 的复制习惯使用。遍历时删除应该使用项目已有的 `SwapRemove` 或索引循环规则。
- 游戏对象频繁创建和删除时，先根据对象数量和生命周期选择 `xx::List`、`Shared/Weak`、对象池或 `BlockLink`。只有需要跨系统长期保存引用时才引入稳定 ID，避免在遍历中保存可能失效的裸指针。

AI 生成游戏时，优先使用下面两种对象模型。`std::vector<struct>` 不是禁止项，但当元素会被回调、UI、定时器或其他对象引用时，直接保存元素地址很容易因为扩容和删除而失效。

##### 大量短生命周期数据：`xx::List` + 倒循环 + `SwapRemoveAt`

子弹、粒子、伤害数字和简单棋子适合值类型。循环每轮都会递减索引。删除当前元素后，末尾元素会移动到当前位置，下一轮继续处理更小的索引：

```cpp
struct Bullet {
    xx::XY pos{}, velocity{};
    bool dead{};

    void Update(float dt) {
        pos += velocity * dt;
        if (/* 超出地图 */) dead = true;
    }
};

xx::List<Bullet> bullets;

void UpdateBullets(float dt) {
    for (int32_t i = bullets.len - 1; i >= 0; --i) {
        auto& bullet = bullets[i];
        bullet.Update(dt);
        if (bullet.dead) bullets.SwapRemoveAt(i);
    }
}
```

这种写法是 O(1) 删除，但不保持元素顺序。循环体的 `--i` 每轮都会执行。删除当前元素后，末尾元素会被换到当前位置，下一轮继续处理更小的索引即可。需要稳定顺序时使用 `RemoveAt()`，或先记录删除项并在更新结束时集中压缩。

##### 有生命周期和引用关系的对象：`xx::Shared` + `xx::Weak`

敌人、任务、效果、UI 控件和会被回调引用的对象适合放在堆上，用 `Shared` 负责拥有，用 `Weak` 处理反向引用和延迟回调。容器只保存拥有引用，对象本身不会因为容器扩容而移动：

```cpp
struct Enemy {
    xx::XY pos{};
    bool dead{};
    xx::Weak<Enemy> target;

    void Update(float dt) {
        // 行为可以访问 target.Lock()，目标销毁后自然失效。
    }
};

xx::List<xx::Shared<Enemy>> enemies;

void AddEnemy() {
    enemies.Emplace(xx::MakeShared<Enemy>());
}

void UpdateEnemies(float dt) {
    for (int32_t i = enemies.len - 1; i >= 0; --i) {
        auto enemy = enemies[i];
        enemy->Update(dt);
        if (enemy->dead) enemies.SwapRemoveAt(i);
    }
}
```

回调中只捕获 `Weak`，不要捕获会延长整个系统生命周期的 `Shared`：

```cpp
auto weakEnemy = xx::Weak<Enemy>(enemy);
onFinished = [weakEnemy] {
    if (auto enemy = weakEnemy.Lock()) enemy->dead = true;
};
```

`Shared` 使用非原子引用计数，适合游戏主线程对象图。不要把同一个对象的 `Shared` 直接当成跨线程同步机制，也不要为数百万个极小粒子逐个创建 `Shared`。高数量、简单数据使用前一种 `List` 模式，复杂生命周期对象使用后一种模式。

##### 不要生成巨型平行数组状态机

常见但难以维护的生成结果是一个巨型 `Update()`，配合 `positions`、`velocities`、`states`、`targets` 多个平行 `std::vector`，再用手动索引维持对象关系。推荐把行为放入小型对象或清晰的系统中，让对象关系由 `Shared/Weak` 表达，让高频数据仍然保持连续存储。

### AI startkit 可编译起点

仓库提供 `examples/ai_startkit` 作为 AI 生成游戏的最小可运行起点。它把本节的三种常用模式放在同一个可编译工程中，便于复制后逐步扩展。

- `xx::List<Bullet>` 保存高频值类型，`Update()` 使用倒循环和 `SwapRemoveAt()`。
- `xx::List<xx::Shared<Actor>>` 保存需要稳定堆对象地址的实体，`Actor::target` 使用 `Weak<Actor>`，回调只捕获 `Weak`。
- `Pulse` 使用 `XX_BEGIN(state)` 和 `XX_YIELD_I(state)` 表达跨帧时间线。
- `GfxInit()` 加载 Orb PNG 资源并准备缓存文字，`Camera` 把 640×360 设计坐标映射到调整后的窗口，同时保持等比缩放和留白。左键点击使用 `Camera::ToLogicPos()` 移动逻辑坐标中的 leader，再用 `Camera::ToScreenPos()` 把标记绘制回窗口像素。
- `Draw()` 只提交矩形、纹理和文字绘制命令，逻辑更新全部位于 `Update()`。程序默认持续运行，可以关闭窗口或按 `Esc` 退出。自动化运行时可以传入 `--seconds 2`。

独立构建和运行命令如下：

根目录常规构建会自动注册并编译 `ai_startkit`：

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DXX12_BUILD_EXAMPLES=ON
cmake --build build -j 8
```

构建产物位于 `build/examples/ai_startkit/ai_startkit.exe`。也可以只编译这个目标：

```powershell
cmake --build build --target ai_startkit -j 8
```

在隔离的隐藏 Win32 desktop 上运行验证：

```powershell
python examples/zookeeper_ds/tools/run_hidden.py 15 build/ai_startkit.log `
    build/examples/ai_startkit/ai_startkit.exe --seconds 2
```

`run_hidden.py` 应报告 `exit 0`。它会创建独立桌面，不会在用户当前桌面弹窗、抢焦点或移动鼠标。默认 startkit 不输出日志，日志文件为空属于正常结果。若需要独立配置 startkit，也可以使用下面的命令：

使用 Debug preset 时，隐藏桌面验证命令使用对应的输出路径：

```powershell
python examples/zookeeper_ds/tools/run_hidden.py 15 cmake-build-debug/ai_startkit.log `
    cmake-build-debug/examples/ai_startkit/ai_startkit.exe --seconds 2
```

Release preset 的目录结构相同，只需将 `cmake-build-debug` 替换为 `cmake-build-release`。

```powershell
cmake -S examples/ai_startkit -B build/ai-startkit -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/ai-startkit --target ai_startkit -j 8
```

如果 AI 修改了对象销毁逻辑，优先保留 `for (int32_t i = list.len - 1; i >= 0; --i)` 这种形式，避免删除后继续访问已经缩短的列表。

### 轻量时间线：`XX_BEGIN` / `XX_YIELD`

短动画、受击闪烁、飘字、剧情步骤、敌人行为和延迟操作，优先考虑 xx12 的 stackless coroutine 宏。它用对象成员保存程序计数，不创建 C++ coroutine frame，适合大量同时运行的小时间线。

```cpp
struct HitEffect {
    int32_t state{};
    float endTime{};
    float alpha{ 1 };

    // 返回 0: 继续，返回 1: 完成。
    int32_t Update(float time) {
        XX_BEGIN(state);
        endTime = time + 0.15f;
        while (time < endTime) {
            alpha = 1;
            XX_YIELD_I(state);
        }
        for (; alpha > 0; alpha -= 0.1f) {
            XX_YIELD_I(state);
        }
        alpha = 0;
        XX_END(state);
        return 1;
    }
};
```

使用这些宏时要遵守以下规则：

- 状态变量必须是对象成员，例如上例的 `state`，不能是每次调用都会消失的局部变量。
- `XX_YIELD` 之后不要依赖局部引用、局部指针或临时对象。需要跨帧保存的数据放到对象成员中。
- 同一个函数中的每个 yield 宏需要位于不同的源码行。
- `XX_YIELD_I` 适合返回整数状态的 `Update()`。普通 `void` 函数使用 `XX_YIELD`。
- 对象销毁时，直接从 `xx::List` 倒循环 `SwapRemoveAt`，不要在 yield 之后继续使用已被删除对象。

xx12 还提供 `xx::Task`、`xx::Tasks`、`TaskGuard` 和 `EventTasks`。需要条件等待、任务组合、事件等待或自动移除时使用它们。大量简单时间线优先使用 `XX_BEGIN` / `XX_YIELD`，复杂异步流程再使用 C++ coroutine 任务。

#### 纹理和图集

- `Texture` 表示 GPU 纹理，`Frame` 表示纹理中的矩形区域。
- 普通精灵优先使用 `Frame` 和 `Quad().DrawFrame()`。UI 图片使用 `Image`，它会在变换阶段缓存四边形。
- `Texture::TryGenerateMipmap()` 应在渲染到纹理结束后调用。当前支持单采样 R8 和 RGBA8 UNORM，RGB8 上传会转换为 RGBA8。
- UI 默认采用预乘 Alpha。新建颜色时要确认资源是否已经预乘，避免半透明边缘发黑或发亮。
- 使用 `RectPacker` 生成图集后，保存每个 `Frame` 的 `uvRect` 和 `anchor`，不要在 `Draw()` 中重新计算图集坐标。

#### 逻辑时间

`GameBase::delta` 是实际帧间隔。简单动画可以直接使用它，碰撞、弹道、棋盘和网络逻辑建议使用固定步长：

```cpp
accumulator = std::min(accumulator + delta, 0.25f);
while (accumulator >= fixedStep) {
    UpdateGameFixed(fixedStep);
    accumulator -= fixedStep;
}
```

暂停、切场景、窗口拖动和调试断点都可能产生较大的 `delta`。不要让单帧的大时间差直接移动游戏对象很长距离。

### 建议 AI 使用的工作流程

1. 先阅读本节和 `AGENTS.md`，确认 `Draw()`、布局同步、隐藏桌面测试等约定。
2. 从 `examples/hello` 或最接近目标游戏的示例复制场景结构，不要从空白工程重新设计主循环。
3. 先生成能编译、能启动、能自动退出的最小版本，再添加资源和玩法。
4. 将逻辑放在 `Update()`，将数据准备放在 `Update()` 或专用缓存函数，将绘制留在 `Draw()`。
5. 每次修改后先运行 Release 编译，再运行 `--seconds` 隐藏桌面冒烟测试。
6. 对规则密集的游戏增加无窗口逻辑测试，对 UI 和纹理增加离屏回读或截图测试。
7. 只有在基础路径稳定后，再使用 `Shader_Quad::Alloc()`、多线程填充、自定义 HLSL 或 `DX12Compute`。

### 推荐的自动验证命令

下面的命令适合 AI 在每轮修改后执行。`run_hidden.py` 会创建隔离的 Win32 desktop，不会在用户当前桌面弹窗、抢焦点或移动鼠标。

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

如果修改了渲染、UI 缓存或资源上传，应该再增加离屏纹理回读或固定输入截图测试。只看到编译成功不能证明变换缓存、裁剪顺序、Alpha 或 mipmap 正确。

---

## 与同类项目的比较

编辑器型引擎与 xx12 面向的工作流不同。下面比较的是适合 AI 生成源码游戏的基础框架。

| 项目 | 主要优势 | AI 生成时的代价 | xx12 的相对位置 |
|---|---|---|---|
| raylib | API 极少、示例多、跨平台好 | UI、资源管线、批处理和大型项目结构需要自行补充 | xx12 更强调 C++ 结构、UI 和默认性能，raylib 更容易被陌生模型直接猜中 |
| SDL3 | 窗口、输入、音频和平台覆盖成熟 | `SDL_RenderTexture()` 的默认路径不是完整游戏框架，批处理和 UI 需要自行组织 | xx12 直接提供游戏循环、UI 和 DX12 2D 路径，SDL3 更适合作为底层平台库 |
| sokol | 代码小、依赖少、后端抽象清晰 | 只提供较低层的图形和平台能力 | xx12 提供更多游戏级组件，sokol 的模块化和跨平台设计值得借鉴 |
| SFML | C++ API 友好、入门成本低 | 高级游戏结构和极限批处理仍需应用层设计 | xx12 默认性能和 UI 设施更强，SFML 的跨平台和生态更强 |
| MonoGame | `SpriteBatch`、Content Pipeline 和模板项目成熟 | 需要 C# 运行时、内容管线和另一套项目习惯 | xx12 更接近原生 C++ 和源码透明运行时，MonoGame 的模板化值得借鉴 |
| 自研裸 DX12 | 理论上限最高 | AI 必须重复处理资源状态、批次、同步和窗口细节 | xx12 把常见优化封装成普通 2D API，生成代码稳定性更高 |

本机对照测试使用 i7-14700K、RX 9070、1280×800、关闭 VSync、Direct3D12 后端、100,000 个 2×2 精灵。xx12 的普通逐精灵提交约为 `0.54～0.80 ms`，SDL3 `SDL_RenderTexture()` 逐精灵提交约为 `11.2～15.4 ms`。这是同机简单精灵场景的默认路径对照，不代表所有项目和所有渲染器设置下的普遍结论。

---

## AI 方向的优化 TODO

以下列表按对 AI 生成稳定性的收益排序。渲染极限不是当前最高优先级，优先级应放在降低错误率、缩短反馈时间和保持默认性能上。

### P0：直接降低生成错误率

- [ ] **项目生成器**。提供 `xx12 new <name>`，生成 CMake、`GameBaseEx`、主场景、资源目录、测试入口和隐藏运行参数。
- [ ] **AI 快速参考页**。将本 README 的核心约定拆成一页 API 速查表，附带常见任务的最小可复制代码。
- [ ] **安全 setter 层**。为 `position`、`size`、`scale`、`visible`、`alpha`、`z`、`Image::color` 等高频字段提供 setter，统一设置 dirty 状态。
- [ ] **Debug 缓存一致性检查**。检测布局字段、变换缓存、裁剪视图排序缓存和绘制缓存的版本不一致，给出具体节点和修复建议。
- [ ] **固定步长辅助类**。提供 `FixedStepper`，统一处理大 `delta`、暂停、最大追帧步数和插值。
- [ ] **输入 ActionMap**。在 GLFW 键值之上提供 `MoveLeft`、`Confirm`、`Pause` 等动作绑定，减少 AI 直接操作按键状态。
- [ ] **CTest 注册**。把 `zookeeper_tests`、其他逻辑测试、渲染回归测试和隐藏桌面冒烟测试加入 CTest。当前仓库已有逻辑测试，但默认 `ctest -N` 仍未注册测试。
- [ ] **固定随机种子和回放**。为游戏逻辑提供统一 seed、输入记录和 deterministic replay，方便 AI 重现用户报告的问题。

### P1：提升生成游戏的结构稳定性

- [x] **生命周期容器示例**。在 `Shared/Weak`、`xx::List`、倒循环 `SwapRemoveAt`、稳定 ID 和 `BlockLink` 之间给出选择指南。优先让 AI 使用已有机制，只有需要跨系统保存实体引用时再引入带版本号的 `EntityId`。
- [ ] **标准碰撞和空间查询封装**。在 `Grid2dAABB`、`Grid2dCircle` 和 Box2D 之上提供 AI 友好的常用接口和示例。
- [ ] **统一场景状态机**。补充初始化、暂停、恢复、退出、过渡和资源释放的标准模板，减少每个项目重复实现 `SwitchScene` 约定。
- [ ] **相机和视口模板**。提供世界坐标、屏幕坐标、跟随、缩放、震动、边界限制和鼠标反变换的标准组件。
- [ ] **资源 manifest**。统一图片、图集、字体、Opus 音频和 Spine 资源的声明、校验、生成和运行时查找。
- [ ] **图集工具增强**。自动生成 `Frame` 常量、锚点、trim 信息、extrude 和 mipmap 配置，减少 AI 手写 UV 坐标。
- [ ] **资源诊断**。纹理找不到、格式不支持、UV 越界、预乘 Alpha 不匹配时，输出资源名、来源文件和修复建议。
- [ ] **标准对象池组件**。为子弹、粒子、飘字、特效和 UI 临时元素提供已验证的复用实现。
- [x] **时间线和协程示例**。补充 `XX_BEGIN` / `XX_YIELD`、`xx::Task`、`Tasks` 和 `EventTasks` 的短范例，明确它们与普通 `Update()` 状态字段的适用边界。
- [ ] **更多最小示例**。增加弹幕、平台跳跃、卡牌、背包、粒子、塔防和地图碰撞的 100～300 行完整示例。

### P2：降低长期维护和编译成本

- [ ] **模块化公共依赖**。把核心、图形、UI、音频、Spine、工具拆成可选目标，缩小 AI 修改后的编译范围。
- [ ] **统一错误模型**。为资源加载、DX12 状态、窗口初始化和 shader 编译提供结构化错误码和上下文信息。
- [ ] **视觉金丝雀测试**。支持固定 seed、固定输入、隐藏桌面截图和像素差异报告。
- [ ] **性能预算测试**。为 Draw call、顶点数、CPU 提交耗时、GPU 帧耗时和内存设置可配置阈值。
- [ ] **录制与回放工具**。保存输入、随机种子、场景状态和关键帧，帮助 AI 在无交互环境中修复问题。
- [ ] **更完整的自定义 shader 示例**。补充后处理、粒子、GPU 计算、纹理数组和材质批次的最小模板。
- [ ] **跨平台评估**。Windows + DX12 是当前明确目标。只有 AI 工作流需要时，再评估 SDL3、Vulkan 或其他后端，避免过早增加抽象层。

### 不应优先投入的方向

- 可视化场景编辑器和 Inspector。
- 复杂反射、序列化对象系统和脚本 VM。
- 为所有项目强制引入 ECS。
- 在已有批处理性能足够时继续增加难以被 AI 正确使用的低层优化。
- 为了理论跨平台而牺牲 Windows/DX12 默认路径的透明度和稳定性。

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
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DXX12_BUILD_EXAMPLES=ON
cmake --build build -j 8
```

根目录常规构建会自动编译 `examples/CMakeLists.txt` 注册的全部示例，其中包括 `ai_startkit`。也可以只编译该目标：

```powershell
cmake --build build --target ai_startkit -j 8
```

> 请在 MSVC x64 Developer Prompt 中执行，或先加载 `VsDevCmd.bat`。默认 `XX12_BUILD_EXAMPLES=ON`。作为 CMake 子项目使用时，链接 `xx12::xx12`。

### MSVC 环境检查

请在 MSVC x64 Developer Prompt 或 Visual Studio Developer PowerShell 中运行 CMake 和 Ninja。普通 PowerShell 可能只通过 `PATH` 找到了 `cl.exe`，但没有加载 MSVC 和 Windows SDK 的头文件路径。常见表现是：

```text
fatal error C1083: Cannot open include file: 'chrono': No such file or directory
```

构建前可以检查当前环境：

```powershell
$env:INCLUDE
Get-Command cl
```

`INCLUDE` 应该包含 MSVC 的 `VC\Tools\MSVC\...\include` 目录以及 Windows SDK 的 include 目录。在 PowerShell 中，可以先把 Visual Studio 环境加载到当前会话，再运行 CMake。路径中的 Visual Studio 版本和版本类型需要按本机安装情况调整：

```powershell
. "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\Launch-VsDevShell.ps1" -Arch amd64 -HostArch amd64
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DXX12_BUILD_EXAMPLES=ON
cmake --build build -j 8
```

如果构建目录是在不完整的工具链环境中配置的，请在 Developer Prompt 或 Developer PowerShell 中重新运行 CMake 配置。CLion 用户应在 CMake Profile 中选择 MSVC Visual Studio 工具链，切换工具链后重新加载 Profile。

CLion 可以直接使用仓库中的 CMake Presets。两个 profile 都启用了 examples，因此 Debug 和 Release 都会生成 `ai_startkit`：

```powershell
cmake --preset debug
cmake --build --preset debug -j 8

cmake --preset release
cmake --build --preset release -j 8
```

Preset 的输出目录分别是 `cmake-build-debug` 和 `cmake-build-release`。例如 Debug 版本的 startkit 路径是 `cmake-build-debug/examples/ai_startkit/ai_startkit.exe`。


---

## 示例与压测命令

创建 AMD 设备时，xx12 默认用独占文件锁为每个并发实例分配独立的着色器缓存目录。后续启动优先复用 `%LOCALAPPDATA%\xx12` 下同名程序的空闲目录。外部指定的 `AMD_SHADER_DISK_CACHE_PATH` 优先。Wine/Proton（如 Steam Deck）下跳过该逻辑，着色器缓存交给 vkd3d-proton 管理。设置 `outputConfig.isolateAmdShaderCache = false` 可将缓存选择交给驱动。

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
示例正常启动时，HDR 模式为 `Auto`，垂直同步关闭，不限帧，状态栏隐藏。指定启动参数可覆盖这些默认值。

- **`F7`** 开关垂直同步（VSync），与限帧开关相互独立。
- **`F8`** 截图并保存到 EXE 同目录（HDR 存 `.jxr`，SDR 存 `.png`），同时将 SDR 图像复制到剪贴板。
- **`F9`** 显示 / 隐藏左上角的渲染帧率、实际 HDR 状态、VSync 和限帧值（每 0.25 秒刷新一次）。
- **`F10`** 在不限帧与 120 FPS 上限之间切换。若之前启用了自定义上限，再次开启时恢复该值。
- **`F11`** 切换游戏的 HDR 和 SDR 输出。HDR 不可用时使用 SDR，Windows 显示设置保持不变。
- **`Ctrl+Shift+Tab`**：显示 / 隐藏内建控制台。
- **`Esc`**：返回主菜单 / 在主菜单退出。

可通过 `GameBase::defaultVSyncKey`、`defaultCaptureKey`、`defaultFPSKey`、`defaultFrameLimitKey` 和 `defaultHDRKey` 修改对应快捷键，设为 `0` 可单独禁用。`GameBase::captureCopyToClipboard`（默认 `true`）控制 `F8` 截图是否同时复制到剪贴板；设为 `false` 时只保存文件，不修改剪贴板。

---

## 目录概览

```text
xx12/
├── src/                # 引擎核心源码（DX12、Shader、UI、BMFont/BMText、音频、手柄、截图等）
│   └── shaders/        # 离线编译为 SM 6.0 (DXIL) 的 HLSL 着色器
├── examples/hello/     # 交互示例与性能压测场景
├── examples/ai_startkit/ # 面向 AI 的最小可编译起点
├── AGENTS.md           # 引擎开发与 AI 协作约定
├── CMakeLists.txt      # 根构建脚本（Unity Build / PCH / DXC / 依赖集成）
└── LICENSE             # MITNC-1.0
```

---

## 许可证

本项目采用 **MIT + NO CLAUDE License (`MITNC-1.0`)**，详情见 [LICENSE](LICENSE)。
