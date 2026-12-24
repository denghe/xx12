# 原版播放器静默抓帧：结论与工具

目标是「不弹窗、走虚拟桌面，还能拿到原版 Kingdom Rush 的真实画面」。

## 1. tank_gpt63 的做法（可用的那种）

`examples/tank_gpt63/tools/reference.py` 从不截屏，全部在播放器内部完成：

- 用 `CreateDesktopW` 建隐藏桌面，`CreateProcessW` + `STARTUPINFO.lpDesktop` 把播放器丢进去；
- SWF 由本机 HTTP 服务器提供，播放器打开的是 `http://127.0.0.1:<port>/probe.swf`；
- 用 FFDec `-importScript` 把 `probe.as` 覆盖到**根时间轴第 2 帧的 DoAction**（AS2），原游戏类全部保留；
- `probe.as` 里 `new flash.display.BitmapData(320,240)` + `im.draw(_root)` 取像素，RLE 压成 `count:argb` 字符串，`LoadVars.sendAndLoad` POST 回服务器写成 PNG；
- 因此不需要 DWM 合成、不需要窗口可见，也不碰用户桌面。

## 2. 为什么不能原样套到 Kingdom Rush

KR 是 AS3：`kingdom-rush-12141.swf` 根时间轴**没有**任何帧脚本（FFDec 导出的 `scripts/` 里没有 `frame_*/DoAction.as`），逻辑全在 DocumentClass `Defense` 里，所以没有可替换的注入点。

按同一思路改写成 AS3 外壳（`src/Main.hx`，Haxe 4.3.6 编到 AVM2）：

- `play.py` 在 8712 端口服务 `wrapper.swf` + `game.swf`，隐藏桌面上启动播放器；
- 外壳用 `Loader` 加载游戏，`bd.draw(this)` 抓帧，二进制 RLE POST 回 `/shot/<name>`，写 PNG；
- 指令通道 `GET /cmd?f=<frame>`，命令写在 `<out>/cmd.txt`（`click x y` / `move x y` / `key code` / `cap name`）。

实测：抓帧链路本身**通了**（能稳定产出 700×600 PNG、30fps 回调正常），但游戏挂不上去——`Defense` 在 `Loader` 里构造时抛 `TypeError: Error #1009`，`loader.content` 始终为 null。AS3 的 `root` 是整棵显示树的根，KR 的 DocumentClass 依赖「自己就是根」，装进别人的 Loader 就崩。

## 3. 窗口级抓图（PNG 真实，但拿不到动态）

`window_shot.ps1` 在**交互桌面**上建窗口但立即 `SetWindowLong(WS_EX_TOOLWINDOW|NOACTIVATE)` + 移到屏幕外，再 `PrintWindow`：

- `PrintWindow(hwnd, hdc, 1)`（`PW_CLIENTONLY`）拿到的是真实画面，客户端就是 700×600，坐标与舞台 1:1；`co.png` 是这么抓的原版预载界面；
- 但在隐藏桌面上同一调用只返回纯白（`h1.png`），因为 Flash 的 D3D 表面没有 DWM 合成；
- 移到屏幕外后 CPU 归零、连续 7~12 秒像素完全相同（`RedrawWindow` 强制重绘也无效），说明窗口不在桌面上时 Flash 不再推进帧；
- `PostMessage(WM_LBUTTONDOWN)` 点击无效（`menu.png` 仍是预载界面）：Flash 用真实光标做命中测试，构造出来的鼠标消息不改变光标位置。

结论：窗口级路径只能拿到**静止帧**，不能试玩。

## 4. 最终采用的方案：A（AS3 注入，全程静默）

链路已经跑通，能真机试玩并逐帧抓图，窗口始终在隐藏桌面上。

**编译注入**：`build_patch.ps1`

1. 把 `patch_block.as` 插进 `Defense.as`（`internal function veznan` 之前），并在构造器里挂 `ENTER_FRAME -> krTick`；
2. 顺手把外部域名全部改到本机（见下面的 2121 坑）；
3. FFDec `-importScript` 重编译，输出 `C:\Soft\kr_live\game.swf`，再 `-decompress` 出 `game_raw.swf` 里搜 `krTick`/`krShot` 自检（会打印 `compiled ... True`）。

**跑一次**：

```
python tools/capshell/play.py C:\Soft\kr_live\runNN --game C:\Soft\kr_live\game.swf --direct \
       --steps "w8;press|but_play;w24;map;w3;go|1|0;w3;pressi|0.0.8.7.2;w2;cap|l1;w6;cap|l2" \
       --timeout 60 --idle 40
```

`--steps` 里 `|` 代表空格（脚本会替换回来），`w数字` 是等待秒数。产物：`runNN/*.png`、`runNN/xlog/00001.txt...`（每条日志一个文件，避免并发 POST 串行错乱）。

**注入进去的指令**（都在 `patch_block.as`）：

| 指令 | 作用 |
|---|---|
| `cap <name>` | `BitmapData.draw(root)` 抓 700×600 帧，RLE POST 回写 PNG |
| `press <name>` | 按实例名递归找对象并派发 MOUSE_DOWN/UP/CLICK；名字支持 `%A7` 这种百分号转义（`§` 字符走 cmd.txt 会乱码） |
| `pressi <a.b.c>` | 按**子节点下标路径**派发点击，最稳（`_root` 起算） |
| `pressg <Class> <x> <y>` | 找类名含 `Class`、全局坐标最接近 (x,y) 的对象点击，用于 `TowerHolder` / `TowerMenuItem` 这类没名字的按钮 |
| `map` | `loadGame("save_1")` 打开世界地图，并把菜单层 `visible=false` 藏掉 |
| `go <level> <diff>` | 走 `Map.startLevel` 直接进关（`1 0` = 第 1 关普通） |
| `level <n> <d>` | 直接 `Game.startLevel`（菜单还没初始化完会 1009，一般用 `go`） |
| `tree` / `tree2` | 递归打印显示树（`tree2` 带类名、全局坐标，深度 5） |
| `thumbs` | 只列 `buttonMode=true` 的可点对象 |
| `probe` | 打印根节点帧号与子节点 |

**踩过的坑**：

- `BitmapData.draw` 抛 `SecurityError #2121`：根影片里挂着 `agi.armorgames.com` 的广告/成就 SWF，跨域内容进显示列表后整棵树都不能取像素。修法是把 `Preloader.as` / `Defense.as` / `§_-GG§/§_-QE§.as` 里的 `http://agi.armorgames.com/`、`http://server.cpmstar.com/` 全换成 `http://127.0.0.1:8712/`，本机服务器对未知路径返回 404，加载直接失败，2121 就没了。
- PowerShell 读 `.ps1` 时按 ANSI 解码，脚本里写 `§` 会变乱码导致 `DirectoryNotFoundException`；用 `[char]0xA7` 拼。
- FFDec 编译出来的代码里，`flash.utils.getQualifiedClassName(...)` 这种全限定调用会 `Error #1065`；在 `Defense.as` 顶部补 `import flash.utils.getQualifiedClassName;` 后用短名即可。
- 对 `DisplayObject` 用 `x["buttonMode"]` 会 `Error #1069`（该属性在 `InteractiveObject` 上），必须先 `as InteractiveObject` 再取。
- 舞台坐标点击（`getObjectsUnderPoint` / `hitTestPoint`）在这个游戏上**经常取不到东西**（地图、塔位大多 `mouseEnabled=false`，靠父级/自定义命中），所以交互一律走 `pressi`/`pressg` 直接给对象派发事件。
- 前三关有教程遮罩（`TutorialIntro`），不跳过时 `MenuBottom` 的下一波按钮点不动；路径 `0.0.8.7.2` 就是 SKIP 按钮。

## 5. 抓到的原版参考帧

`ref/` 下是这一轮在原版里实际跑出来的画面（700×600，隐藏桌面上抓的）：

| 文件 | 内容 |
|---|---|
| `00_preloader.png` | 预载界面（logo / PLAY / v1.13） |
| `02_menu.png` | 主菜单（START / CREDITS / 版本水印） |
| `03_slots.png` | 存档槽选择（ONLINE SAVE / LOCAL SAVE ×3） |
| `04_worldmap.png` | 世界地图（0/62 星，Southport 的 START HERE） |
| `05_l1_tutorial.png` | 第 1 关教程页（OBJECTIVE / SKIP THIS! / NEXT!） |
| `06_l1_prebattle.png` | 第 1 关开战前（金币 265、心 20、WAVE 0/7、8 个塔位） |
| `07/08_l1_wave1_*.png` | 第 1 波三只哥布林沿路推进 |
| `09_l1_buildmenu.png` | 塔位建塔菜单（70 / 70 / 100 / 125 四选一） |
| `10_l1_archer.png` | 建好一座弓箭塔（金币 265→195） |


## 5. 2026-12-24 追加指令（已编入 game.swf）

- `pressc <类名子串>`：深度优先找第一个 `getQualifiedClassName` 包含子串的对象，无视坐标直接派发 `MOUSE_DOWN/UP/CLICK`
  （适合跟随 OS 真实光标、坐标抓不准的 `PowerPointer*` 等对象）。
- `hoverc <类名子串>`：同上匹配，派发 `ROLL_OVER`（注意 Flash `ROLL_OVER` 常量字符串是驼峰 `"rollOver"`，故指令内部映射）。
- `evp <MouseEvent静态常量名> <a.b.c...>`：对子索引路径末端对象派发指定鼠标事件，常量名写 `ROLL_OVER` / `ROLL_OUT` / `MOUSE_DOWN` / `MOUSE_UP` / `CLICK`
  （函数内通过 `flash.events.MouseEvent[常量名]` 转成 `"rollOver"`/`"mouseDown"` 等真实事件串）。
  例：`TutorialIntro` 在战役第 1 关根路径 `0.0.8.7`，页 1/2 的 NEXT=`.1`、SKIP=`.2`，页 3 GotIt=`.1`。
- `play.py --gap <秒>`：命令写入间隔（默认 0.4）。注意每个 `cap` 的 `krShot` 在 AS3 里做 42 万像素 RLE 编码会阻塞主线程约 0.5s，
  连续 `cap` 在真机时间线上间隔较大；抓 0.4s 的短入场动画慎用。
- `mkpowersign <x> <y>`：调试用——按 `NotificationPowerFireball/Reinforcement.onExit` 的方式在 `Level1` 上创建 `new SignNewPower(Point(x,y))` 并加入 `level.decals`，用于验证「NEW POWER!」气泡真机落位。
