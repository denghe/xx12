# hello · UI Gallery

从主菜单左列前三个入口进入。顶部的 Controls、Views、Windows 可直接切页。点击页面标题右侧的图标按钮切换九套主题，Reset 恢复当前页的初始数据。页脚显示对应源文件。

三张图都按基础控件、数据视图、浮动窗口从上到下排列。同一行可以对比各套主题的控件样式，同一列可以看一套主题在三个场景里的用法。

**Orbit · 星空、Alpine · 山野、Arcade · 像素街机**

![三行分别是基础控件、数据视图和窗口，三列分别是 Orbit、Alpine 和 Arcade](ui-gallery.jpg)

**Bloom · 樱花湖畔、Forge · 工业机甲、Tide · 晴日海岸**

![三行分别是基础控件、数据视图和窗口，三列分别是 Bloom、Forge 和 Tide](ui-gallery-extra.jpg)

**Realm · 奇幻 RPG、Vector · 太空战术 HUD、Loot · 像素地牢**

![三行分别是基础控件、数据视图和窗口，三列分别是 Realm、Vector 和 Loot](ui-gallery-games.jpg)

| 游戏皮肤 | Controls 角色卡 | Views 列表和事件 | Windows 消息示例 |
| --- | --- | --- | --- |
| Realm | 骑士、声望、生命和法力 | 任务、经验和金币奖励 | 公会信标 → 公会日志，按 Cast 施法 |
| Vector | 截击机、信用点、护盾和推力 | 星区、距离和舰船数 | 飞行通信 → 小队遥测，按 Transmit 发报 |
| Loot | 盗贼、金币、生命和经验 | 道具、数量和售价 | 地牢电台 → 队伍日志，按 Call 呼叫 |

## 按效果找源码

| 想复用的效果 | 入口 | 关键 API |
| --- | --- | --- |
| 角色卡、加分、名字输入和只读字段 | [scene_ui_basic.cpp](scene_ui_basic.cpp) 的 `Build` | `LabelButton::onClicked`、`TextInput::onChanged`、`Label::Calc` |
| 进度条联动、职业选择、徽章开关 | [scene_ui_basic.cpp](scene_ui_basic.cpp) 的 `meter` 和 `toggle` | `Slider`、`DropDownList`、`CheckBox` |
| 双向拖动列表、滚轮逐行移动 | [scene_ui_views.cpp](scene_ui_views.cpp) 的 `Build` 和 `OnMouseWheel` | `ScrollView::MakeContent`、`UpdateContentPosition` |
| 批量追加、限制条数、清空日志 | [scene_ui_views.cpp](scene_ui_views.cpp) 的 `Append` 和 `push` | `LogView::Text`、`ScrollToEnd`、`ClearLogs` |
| 取色、透明度、点击色板、编辑十六进制颜色 | [scene_ui_views.cpp](scene_ui_views.cpp) 的 `picker` | `ColorPicker::SetColorEx`、`callbackWhenDragging`、`Button` |
| 可拖动窗口、任务栏、动态创建、最小化与还原 | [scene_ui_window.cpp](scene_ui_window.cpp) 的 `Open` 和 `Spawn` | `Window::SetTaskBar`、`BringToFront`、`onResized` |
| 跨窗口传递消息 | [scene_ui_window.cpp](scene_ui_window.cpp) 的 `send` | `TextInput::onSubmit`、`Weak<LogView>::Lock` |

窗口页可在左侧输入消息，按 Enter 或发送按钮，右侧日志会显示消息和强度。前六套主题使用 Transmitter 和 Signal log，发送按钮为 Ping。New window 和任务栏最左边的按钮会新建快照窗口。关闭日志后，Reset 能重新打开它。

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
- **Tide 的描边面板**见 `Gallery::Panel`。面板下方垫一层向右、向下各偏移 5 像素的深蓝阴影，预览图内缩 2 像素以保留描边。窗口横幅的插画取景见 [scene_ui_window.cpp](scene_ui_window.cpp) 的 `cut.uvRect`。
- **游戏皮肤的九宫格**见 `GameSurface` 和 `FramedPanel`。[game-skins.png](ui/game-skins.png) 的三行依次对应 Realm、Vector、Loot，五列依次是输入框及普通按钮、主按钮、次按钮、面板、滑块。每格 48 × 48，前四列的中心矩形为 `{22, 22, 4, 4}`，最后一列整格缩放。面板、下拉弹层和窗口共用第四列。[game-canvas.png](ui/game-canvas.png) 按相同行序存放三张 640 × 400 背景。
- **Loot 的点阵字**见 `PixelFont`。[pixel.png](ui/pixel.png) 每行 16 格，每格 6 × 10。字形由 `BMFont::Init` 映射至英文字母、数字和少量标点，小写字母复用大写字形。标题使用最近邻采样，动态输入内容另用中英文字库。
- **游戏数据的替换**见 `Gallery::Sample`。各场景的样例表按通用、Realm、Vector、Loot 排列。切换皮肤后职业按选项序号对应，数据页按原有日志编号展示对应的事件文案，窗口页保留已发送的消息。两条角色属性初值为 72% 和 38%，方便同时对比主色和辅色。

### 共用配置

- `Gallery::MakeSkin` 在本地配置九宫格、焦点颜色、下拉菜单、滚动条和窗口。新场景可以单独复制需要的控件配置，保留全局 `gg.uiDefaults`。
- `Gallery::Slider` 在 `Commit()` 前设置滑块和左右留白，6 像素轨道对应 36 像素点击区。尺寸单位基于 1280 × 800 设计画布。
- `Gallery::Symbol` 从 [icons.png](ui/icons.png) 裁切 64 × 64 的白色图标，`Glyph` 负责着色。图集每行八个，顺序对应 `Icon` 枚举。
- 布局属性在初始化后变化时调用 `FillTrans()`，子节点受影响时调用 `FillTransRecursive()`。窗口的 `onResized` 由 `RefreshLayout()` 触发，随后引擎递归更新内容。装饰面板在 `TransUpdate()` 缓存缩放参数，`Draw()` 只提交绘制。
- 主题选择在本次运行内跨页保留。切换主题时保留当前页的表单、颜色和日志数据，重新建立窗口和滚动位置。切页时重新初始化示例数据。

## 导出 AI 参考图

在仓库根目录执行以下命令。第二条复用仓库的隐藏桌面启动脚本，通过 DX12 后缓冲导出 27 张 1280 × 800 的 SDR PNG，不占用剪贴板。

```powershell
cmake --build build --config Release --target hello --parallel 6
python examples/zookeeper_ds/tools/run_hidden.py 30 build/hello-ui.log build/examples/hello/Release/hello.exe --ui-capture build/hello-ui
```

文件名为 `{basic,views,window}-{Orbit,Alpine,Arcade,Bloom,Forge,Tide,Realm,Vector,Loot}.png`，重新导出会覆盖同名文件。给 AI 参考时，可一起提供截图、对应场景的 `.cpp` 和 `ui_gallery.h/.cpp`。要复用像素地牢的角色卡，可选 `basic-Loot.png`、`scene_ui_basic.cpp` 和主题配置，再附上 `ui/game-skins.png`、`ui/loot.png`、`ui/icons.png` 和 `ui/pixel.png`，指明需要的区域和交互。
