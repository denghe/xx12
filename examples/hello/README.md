# hello · UI Gallery

从主菜单左列前四个入口进入。顶部的 Controls、Views、Windows、Settings 可直接切页。点击页面标题右侧的图标按钮切换九套主题。前三页用 Reset 恢复初始数据，Settings 使用 Defaults 和 Apply。页脚显示对应源文件。

三张图都按基础控件、数据视图、背包与装备、游戏设置从上到下排列。同一行可以对比各套主题的控件样式，同一列可以看一套主题在四个场景里的用法。

**Orbit · 星空、Alpine · 山野、Arcade · 像素街机**

![四行分别是基础控件、数据视图、背包与装备和游戏设置，三列分别是 Orbit、Alpine 和 Arcade](ui-gallery.jpg)

**Bloom · 樱花湖畔、Forge · 工业机甲、Tide · 晴日海岸**

![四行分别是基础控件、数据视图、背包与装备和游戏设置，三列分别是 Bloom、Forge 和 Tide](ui-gallery-extra.jpg)

**Realm · 奇幻 RPG、Vector · 太空战术 HUD、Loot · 像素地牢**

![四行分别是基础控件、数据视图、背包与装备和游戏设置，三列分别是 Realm、Vector 和 Loot](ui-gallery-games.jpg)

| 游戏皮肤 | Controls 角色卡 | Views 列表和事件 | Windows 角色背景 |
| --- | --- | --- | --- |
| Realm | 骑士、声望、生命和法力 | 任务、经验和金币奖励 | 林间城堡 |
| Vector | 截击机、信用点、护盾和推力 | 星区、距离和舰船数 | 太空舰队 |
| Loot | 盗贼、金币、生命和经验 | 道具、数量和售价 | 火炬地牢 |

## Shader 示例

主菜单的中、右两列有 15 个 Shader 示例，左列另有 `CRT: In-Game Pipeline`，合计覆盖引擎初始化的 14 个 shader。入口见 [scene_menu.cpp](scene_menu.cpp)，各场景的初始化和绘制见 [scene_shaders.cpp](scene_shaders.cpp)。其中 `QuadGray`、`QuadOutline`、`QuadTilingOffset` 和 `QuadSDF` 演示 `Quad` 的不同绘制模式。

- **Tiled**：每格用两个 8 位数分别表示单行图集索引和亮度。
- **TiledEx**：`SceneShaderTiledEx` 把 [Alpine](ui/alpine.png) 按 40 × 31 像素划成 22 列、16 行。`LoadTiledTextureEx` 为每格保存一个 16 位索引。按行编号的 0～351 还原山景，65535 超出这张图的范围，露出下层的 [Orbit](ui/orbit.png) 星空。移动鼠标查看格子坐标和当前索引，按住空格暂停切换，松开继续。

- **CRT in-game pipeline**：`SceneCRTGame` 演示 320×240 画面叠加 CRT 扫描线的完整合成流程。内嵌的源图 [ooo.png](ooo.png)（2560×1920，即 320×240 的 8 倍图，资源名 `CRTSOURCE`）先用最近邻缩回 320×240 源表面，再依次经过 `FillGap().Draw`（`u_gap = 震动偏移 / 320×240`）、`ShockWave().Draw`（`u_resolution = 320×240`，点击画面触发大冲击波并演示震动裁边），最后在 `isFilter` 为真时用 `CRT().Draw` 按整数倍输出。进入该场景时 hello 窗口切到源图的尺寸 2560×1920（`scale = min(window_h / 240, window_w / 320) = 8`，4:3 画面铺满窗口，`u_resolution = 2560×1920`），离开场景时恢复进入前的窗口尺寸；在其它尺寸的窗口里仍按窗口内最大整数倍居中绘制并带背景与紫色边框。空格切换 `isFilter`。CRT 扫描线周期为 π 像素（uv 先映射到 -1～1 再乘表面像素高度），R/B 与 G 相位相差 90°，幅度 20%。

![CRT in-game pipeline 场景：源图经 320×240、FillGap、ShockWave、x8 放大后由 CRT 扫描线输出到 2560×1920 窗口](crt-game.png)

## Windows · RPG 背包与装备

从主菜单的 **UI Windows (Inventory)** 或顶部 **Windows** 进入。九套主题共用一个角色和同一份物品表，适合对比配色、边框和稀有度标识。

- **Equipment** 显示头盔、护甲、靴子、武器、盾牌和戒指。更换装备会更新角色图层、攻击、防御和暴击率。拖到角色窗口可穿戴，拖回背包可卸下。右键也能直接穿脱。
- **Backpack** 有 20 格，初始占用 18 格。用 All、Gear、Supplies 筛选，Sort 按稀有度从高到低整理。把物品拖到另一件物品上可交换位置。换装时旧装备回到新装备的原格，满包时也可以替换。
- **Item details** 显示单件加成和替换后的差值。初始选中 Emberfang，点击 Equip 后，攻击从 30 变为 46，暴击率从 15% 变为 13%。选中已穿戴装备时，差值表示卸下后的变化。
- **补给和金币**。右键或点击 Use 使用一份补给。生命或法力已满时，对应恢复物品不会消耗。Might tonic 和 Ironcap 分别增加本次展示的攻击和防御。Sell 每次出售一件或一份，已穿戴的物品需要先卸下。
- **窗口管理**。拖动标题栏可移动窗口，点击任务栏图标可恢复最小化窗口。点击物品会重新打开已关闭的详情窗口。Arrange 或任务栏最左侧按钮会恢复三个窗口的布局并保留物品。切换主题保留背包、装备、属性、筛选和选中项。Reset 或离开后重新进入此页会恢复初始数据。

## Settings · 游戏设置

从主菜单的 **UI Settings** 或顶部 **Settings** 进入。设置项参考 xx11 的 joypad 示例，面板、图标、字体和预览图跟随 hello 当前主题。

- **Audio** 可分别调节总音量、音乐和音效。点击喇叭静音，再点一次恢复上次的音量。还可以选择切到后台时静音。
- **Accessibility** 可调节屏震、伤害数字和失焦暂停。点击中间的预览图触发一次受击，对比不同屏震强度和伤害数字的效果。
- **Display** 用滑条调亮度，左右箭头轮换窗口模式、分辨率、帧率上限和渲染器。另有垂直同步与 FPS 开关。预览图里的 FPS 标签演示所选上限。
- **Controls** 提供键位说明和手柄设置。可调整摇杆布局、死区和震动，也可切换副武器自动射击、自动狂热与操作提示。点击 Done、弹窗外部或按 Esc 关闭弹窗。
- **Retro effects** 可在预览图上叠加 CRT 扫描线、显示器边框和半调网点。

切换主题会保留草稿。**Apply** 把设置保留到本次运行结束，离开页面后再进入会载入上次应用的值。**Defaults** 只重置草稿，点击 Apply 后才会保留。所有设置都只用于展示交互和预览，不更改实际音量、显示模式、渲染器或输入配置。Clear progress 只显示说明，不读写存档。

## 按效果找源码

| 想复用的效果 | 入口 | 关键 API |
| --- | --- | --- |
| 角色卡、加分、名字输入和只读字段 | [scene_ui_basic.cpp](scene_ui_basic.cpp) 的 `Build` | `LabelButton::onClicked`、`TextInput::onChanged`、`Label::Calc` |
| 进度条联动、职业选择、徽章开关 | [scene_ui_basic.cpp](scene_ui_basic.cpp) 的 `meter` 和 `toggle` | `Slider`、`DropDownList`、`CheckBox` |
| 双向拖动列表、滚轮逐行移动 | [scene_ui_views.cpp](scene_ui_views.cpp) 的 `Build` 和 `OnMouseWheel` | `ScrollView::MakeContent`、`UpdateContentPosition` |
| 批量追加、限制条数、清空日志 | [scene_ui_views.cpp](scene_ui_views.cpp) 的 `Append` 和 `push` | `LogView::Text`、`ScrollToEnd`、`ClearLogs` |
| 取色、透明度、点击色板、编辑十六进制颜色 | [scene_ui_views.cpp](scene_ui_views.cpp) 的 `picker` | `ColorPicker::SetColorEx`、`callbackWhenDragging`、`Button` |
| 可拖动窗口、任务栏、最小化与还原 | [scene_ui_window.cpp](scene_ui_window.cpp) 的 `Open` 和 `Arrange` | `Window::SetTaskBar`、`BringToFront`、`onResized` |
| 物品表、换装、满包检查、消耗、出售 | [inventory.h](inventory.h) 的 `Inventory` | `Apply`、`Blocked`、`Total`、`Sell` |
| 跨窗口拖放、格子交换和筛选 | [scene_ui_window.cpp](scene_ui_window.cpp) 的 `ItemSlot`、`Drop` 和 `ShowBag` | `Button::OnMouseMove`、`PosInArea`、`Inventory::Swap` |
| 分层角色、稀有度、穿脱属性差值 | [scene_ui_window.cpp](scene_ui_window.cpp) 的 `ShowEquipment` 和 `ShowDetails` | `Frame`、`Image`、`Tint` |
| 音量与静音、滑动开关、左右切换选项 | [scene_ui_settings.cpp](scene_ui_settings.cpp) 的 `Level`、`Toggle` 和 `Choice` | `Slider::SetValueEx`、`CheckBox::onValueChanged`、`Button::onClicked` |
| 画面滤镜、受击预览和弹窗 | [scene_ui_settings.cpp](scene_ui_settings.cpp) 的 `MakePreview`、`RefreshPreview`、`Update` 和 `Show` | `Image`、`FillTransRecursive`、`Background`、`PushUIModal` |
| 整数缩放 + CRT 合成管线（FillGap / ShockWave / 边框 / CRT） | [scene_shaders.cpp](scene_shaders.cpp) 的 `SceneCRTGame` | `FillGap().Draw`、`ShockWave().Draw`、`CRT().Draw` |

[inventory.png](ui/inventory.png) 上半部按每行 8 格、每格 32 × 32 排列。0 至 17 是装备，18 至 23 是补给，24 和 25 是金币、背包，26 至 31 是空装备栏剪影。下方的白色光芒由稀有度着色。[adventurer.png](ui/adventurer.png) 每行 7 格，每格 96 × 112。前 9 帧按主题顺序存放背景，第 10 帧是基础角色，之后每个装备图层的帧号为 `10 + 物品 ID`，从 0 开始计数。

## 按风格找配置

主题表在 [ui_gallery.cpp](ui_gallery.cpp) 的 `themes` 中。字段顺序见 [ui_gallery.h](ui_gallery.h) 的 `Palette`。所有插画和图标都由 [ui.rc](ui.rc) 编进可执行文件。除 Loot 的点阵标题外，标题使用 Windows 系统字体，输入框和角色名沿用引擎的中英文字库。

| 主题 | 画布 / 面板 | 主色 / 辅色 | 面板 / 控件圆角 | 标题 | 插画 |
| --- | --- | --- | --- | --- | --- |
| Orbit | `#0C101C` / `#161D2E` | `#5BE3D0` / `#B39BFF` | 18 / 10 | Bahnschrift | [环形行星](ui/orbit.png) |
| Alpine | `#EFECE2` / `#FFFEF8` | `#126B57` / `#BB5528` | 8 / 5 | Georgia | [山间瞭望塔](ui/alpine.png) |
| Arcade | `#170F29` / `#2B1B46` | `#FFCF55` / `#FF81BC` | 0 / 0 | Consolas | [像素城市](ui/arcade.png) |
| Bloom | `#FFF0F4` / `#FFFCFE` | `#BE3264` / `#8051AD` | 24 / 21 | Trebuchet MS | [樱花与鸟居](ui/bloom.png) |
| Forge | `#141516` / `#232528` | `#FF852F` / `#FFD15B` | 0 / 切角 | Impact | [厂区与机甲](ui/forge.png) |
| Tide | `#DFF5FE` / `#FFFFFF` | `#085ECB` / `#D34922` | 12 / 7 | Candara | [灯塔与帆船](ui/tide.png) |
| Realm | `#091E1E` / `#112E2B` | `#F2C56B` / `#72E5BD` | 宝石金边 / 双描边 | Palatino Linotype | [城堡与旅人](ui/realm.png) |
| Vector | `#07121B` / `#0C202E` | `#C6FA60` / `#68D8F1` | 四角刻线 / 切角 | Bahnschrift | [战机编队](ui/vector.png) |
| Loot | `#231522` / `#39222A` | `#FFCB4B` / `#79EDB4` | 铆钉木框 / 像素厚边 | [自制点阵字](ui/pixel.png) | [地牢宝箱](ui/loot.png) |

### 复用主题细节

- **Bloom 的胶囊按钮**用 `MakeRoundedS9(48, 21, 1, ...)` 生成。九宫格每边保留 `ceil(圆角 + 描边 + 1)` 像素，中间还需留出可拉伸区域。此处两边各占 23 像素，中心宽度为 2 像素。
- **Forge 的切角按钮和输入框**共用 `CutCornerSkin(fill, outline)`。它在 24 × 24 纹理的左上、右下切角，只拉伸中间的行和列。角色卡的 20 段进度条见 [scene_ui_basic.cpp](scene_ui_basic.cpp) 的 `meter`，分隔线固定在轨道上，拖动时只改变填充宽度。
- **Tide 的描边面板**见 `Gallery::Panel`。面板下方垫一层向右、向下各偏移 5 像素的深蓝阴影，预览图内缩 2 像素以保留描边。
- **游戏皮肤的九宫格**见 `GameSurface` 和 `FramedPanel`。[game-skins.png](ui/game-skins.png) 的三行依次对应 Realm、Vector、Loot，五列依次是输入框及普通按钮、主按钮、次按钮、面板、滑块。每格有效区域为 48 × 48，四边及四角向外复制 1 像素（extrude），相邻扩边之间再留 1 像素透明间隔（padding），防止缩放时串色。首格从 `(2, 2)` 取图，横纵步长均为 51 像素。前四列的中心矩形为 `{22, 22, 4, 4}`，最后一列整格缩放。面板、下拉弹层和窗口共用第四列。[game-canvas.png](ui/game-canvas.png) 按相同行序存放三张 640 × 400 背景。
- **Loot 的点阵字**见 `PixelFont`。[pixel.png](ui/pixel.png) 每行 16 格，每格 6 × 10。字形由 `BMFont::Init` 映射至英文字母、数字和少量标点，小写字母复用大写字形。标题使用最近邻采样，动态输入内容另用中英文字库。
- **游戏数据的替换**见 `Gallery::Sample`。基础控件和数据视图的样例表按通用、Realm、Vector、Loot 排列。切换皮肤后职业按选项序号对应，数据页按原有日志编号展示对应的事件文案。基础控件页两条角色属性初值为 72% 和 38%，方便同时对比主色和辅色。

### 共用配置

- `Gallery::MakeSkin` 在本地配置九宫格、焦点颜色、下拉菜单、滚动条和窗口。新场景可以单独复制需要的控件配置，保留全局 `gg.uiDefaults`。
- `Gallery::Slider` 在 `Commit()` 前设置滑块和左右留白，6 像素轨道对应 36 像素点击区。尺寸单位基于 1280 × 800 设计画布。
- `Gallery::Symbol` 从 [icons.png](ui/icons.png) 裁切 64 × 64 的白色图标，`Glyph` 负责着色。图集每行八个，顺序对应 `Icon` 枚举。
- 布局属性在初始化后变化时调用 `FillTrans()`，子节点受影响时调用 `FillTransRecursive()`。窗口的 `onResized` 由 `RefreshLayout()` 触发，随后引擎递归更新内容。装饰面板在 `TransUpdate()` 缓存缩放参数，`Draw()` 只提交绘制。
- 主题选择在本次运行内跨页保留。切换主题时保留当前页的表单、颜色和日志数据，重新建立窗口和滚动位置。切页时前三页重新初始化示例数据，设置页保留已应用的值。

## 导出 AI 参考图

在仓库根目录执行以下命令。第二条复用仓库的隐藏桌面启动脚本，通过 DX12 后缓冲导出 36 张 1280 × 800 的 SDR PNG，不占用剪贴板。

```powershell
cmake --build build --config Release --target hello --parallel 6
python examples/zookeeper_ds/tools/run_hidden.py 30 build/hello-ui.log build/examples/hello/Release/hello.exe --ui-capture build/hello-ui
```

文件名为 `{basic,views,window,settings}-{Orbit,Alpine,Arcade,Bloom,Forge,Tide,Realm,Vector,Loot}.png`，重新导出会覆盖同名文件。给 AI 参考时，可一起提供截图、对应场景的 `.cpp` 和 `ui_gallery.h/.cpp`。要复用像素地牢的背包，选 `window-Loot.png`、`scene_ui_window.h/.cpp` 和 `inventory.h`，再附上 `ui/inventory.png`、`ui/adventurer.png` 及所需的主题图集。

要复用游戏设置面板，可以选 `settings-Realm.png`、[scene_ui_settings.h](scene_ui_settings.h)、[scene_ui_settings.cpp](scene_ui_settings.cpp) 和公共主题源码，附上 `ui/icons.png`、`ui/realm.png`、`ui/game-skins.png`、`ui/game-canvas.png`。
