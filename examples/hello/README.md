# hello · UI Gallery

从主菜单左列前三个入口进入。顶部的 Controls、Views、Windows 可直接切页，右上角 Theme 切换样式，Reset 恢复当前页的初始数据。页脚显示对应源文件。

![三行分别是基础控件、数据视图和窗口，三列分别是 Orbit、Alpine 和 Arcade](ui-gallery.jpg)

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

窗口页可在 Transmitter 输入消息，按 Enter 或 Ping，右侧 Signal log 会显示消息和信号强度。New window 和任务栏最左边的按钮会新建快照窗口。关闭 Signal log 后，Reset 能重新打开它。

## 按风格找配置

主题表在 [ui_gallery.cpp](ui_gallery.cpp) 的 `themes` 中。字段顺序见 [ui_gallery.h](ui_gallery.h) 的 `Palette`。所有插画和图标都由 [ui.rc](ui.rc) 编进可执行文件。标题使用 Windows 系统字体，输入框和角色名沿用引擎的中英文字库。

| 主题 | 画布 / 面板 | 主色 / 辅色 | 面板 / 控件圆角 | 标题 | 插画 |
| --- | --- | --- | --- | --- | --- |
| Orbit | `#0C101C` / `#161D2E` | `#5BE3D0` / `#B39BFF` | 18 / 10 | Bahnschrift | [环形行星](ui/orbit.png) |
| Alpine | `#EFECE2` / `#FFFEF8` | `#126B57` / `#BB5528` | 8 / 5 | Georgia | [山间瞭望塔](ui/alpine.png) |
| Arcade | `#170F29` / `#2B1B46` | `#FFCF55` / `#FF81BC` | 0 / 0 | Consolas | [像素城市](ui/arcade.png) |

- `Gallery::MakeSkin` 在本地配置九宫格、焦点颜色、下拉菜单、滚动条和窗口。新场景可以单独复制需要的控件配置，保留全局 `gg.uiDefaults`。
- `Gallery::Slider` 在 `Commit()` 前设置滑块和左右留白，6 像素轨道对应 36 像素点击区。尺寸单位基于 1280 × 800 设计画布。
- `Gallery::Symbol` 从 [icons.png](ui/icons.png) 裁切 64 × 64 的白色图标，`Glyph` 负责着色。图集每行八个，顺序对应 `Icon` 枚举。
- 布局属性在初始化后变化时调用 `FillTrans()`，子节点受影响时调用 `FillTransRecursive()`。窗口的 `onResized` 由 `RefreshLayout()` 触发，随后引擎递归更新内容。装饰面板在 `TransUpdate()` 缓存缩放参数，`Draw()` 只提交绘制。
- 主题选择在本次运行内跨页保留。切换主题时保留当前页的表单、颜色和日志数据，重新建立窗口和滚动位置。切页时重新初始化示例数据。

## 导出 AI 参考图

在仓库根目录执行以下命令。第二条复用仓库的隐藏桌面启动脚本，通过 DX12 后缓冲导出九张 SDR PNG，不占用剪贴板。

```powershell
cmake --build build --config Release --target hello --parallel 6
python examples/zookeeper_ds/tools/run_hidden.py 30 build/hello-ui.log build/examples/hello/Release/hello.exe --ui-capture build/hello-ui
```

文件名为 `{basic,views,window}-{Orbit,Alpine,Arcade}.png`，重新导出会覆盖同名文件。给 AI 参考时，可一起提供截图、对应场景的 `.cpp` 和 `ui_gallery.h/.cpp`。例如，要复用浅色双向列表，选 `views-Alpine.png`、`scene_ui_views.cpp` 和主题配置，指明只需要 ScrollView 区域。
