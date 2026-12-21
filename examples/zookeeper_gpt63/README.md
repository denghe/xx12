# Zoo Keeper

从 `examples/zookeeper.swf` 移植的 C++23 / xx12 示例，使用 DirectX 12 和 XAudio2。保留原来的日文画面、英文菜单和 350 × 360 舞台，默认按两倍大小显示。窗口缩放时保持宽高比。

## 构建与运行

在 CLion 中打开仓库根目录，选择 `zookeeper_gpt63` 目标并运行。也可以在带有 Windows SDK 的 Visual Studio x64 开发者终端中，从仓库根目录执行以下命令。

```powershell
cmake -S . -B build/zoo -G Ninja -DCMAKE_BUILD_TYPE=Release -DXX12_BUILD_EXAMPLES=ON
cmake --build build/zoo --target zookeeper_gpt63
.\build\zoo\examples\zookeeper_gpt63\zookeeper_gpt63.exe
```

图集和声音通过 `resources.rc` 编入程序。运行时无需 SWF、Flash Player 或外部资源目录。

## 操作

- 点击 GAME START 或按 Enter 开始。依次点击上下或左右相邻的两个动物，或按住一个动物向相邻格拖动。同一格再点一次可取消选择。
- 横向或纵向排成至少三个相同动物即可消除。无效交换自动回退。直接点击粉色轮换牌，消除它当前显示的全部同类动物。
- 右上角显示各动物的进度和本关目标。前九关需要每种动物各捕获「关卡数 + 2」只。第七关起加入第八种动物，第十关为无尽模式。
- 可以操作棋盘时，按 P 或 Esc 暂停，再次按键或单击画面继续。M 或音符按钮切换背景音乐。QUIT 返回标题，标题页按 Esc 退出。
- 结算页的 RETRY 或 Enter 可重玩。SUBMIT SCORE 将本局成绩写入 `%LOCALAPPDATA%\xx12\ZooKeeper\scores.txt`，HI-SCORE 显示本机前十名。

## 实现与差异

`game.cpp` 以 120 Hz 采样推进，单个逻辑步只推进原版 15 Hz 帧的八分之一，因此游戏速度保持原样，渲染则按显示器刷新率运行。每条线的分数为 `关卡 × 10 × 2^(长度 - 3) × 2^(连锁序号 - 1)`，单条上限为 9999 分。交叉线分别计分和计数。每关初始时间为半条，满条可用秒数为 `55 - 5 × 关卡`。消除时暂停计时，并按消除数量和连锁序号回补。

`main.cpp` 负责输入、音频、界面和绘制。画面变化时在 Update 中准备精灵列表，Draw 只提交绘制。图集取自原 SWF 的图形、按钮和动画帧，坐标见 `atlas.h`。音频按原采样区间解码为 WAV，文件名前缀对应 SWF 声音编号。

程序直接进入标题，略过网络加载片头。棋子下落采用原版的加速步进，交换和回退使用五帧动作，消除先显示惊讶表情再消失，特殊牌、无解重排、过关、倒计时警告和游戏结束都保留了对应的时间轴节奏。故事页使用 SWF 中的场景帧和过场遮罩。额外支持拖动和键盘操作。原 Shockwave 在线积分服务改成本地记录，制作人员页保留画面并省略外部网页跳转。

## 逻辑测试

```powershell
cmake --build build/zoo --target zookeeper_tests
.\build\zoo\examples\zookeeper_gpt63\zookeeper_tests.exe
```

测试无需图形窗口。固定棋局覆盖交换回退、计时、暂停、交叉消除、最后一种动物提示、特殊牌、无解重排、过关和结束。随机模拟逐一比较相邻交换判定与交换后的全盘扫描。
