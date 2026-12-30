# 钻头飞船美术工具

`concepts/` 保存 01–18 号概念图、比例草图和 07、14 号单独裁图。`reference/` 保存船身和钻头的坐标参考图、钻头放大图。`renders/` 保存预览和透明图集。

## Blender 版（完整三维飞船）

用 Blender 5.3.1 打开下列整船工程，按空格播放，按小键盘 0 切换相机视图。部件工程中只保存模型及其动画，相机和灯光在装配时加入。

| 型号 | 机身 | 钻头 | 整船 | 预览及图集 |
|---|---|---|---|---|
| 07 | [白甲单推进器](blender/parts/body07.blend) | [四头螺旋钻](blender/parts/drill07.blend) | [07](blender/miner07.blend) | [GIF](renders/miner07-blender.gif) · [斜视](renders/miner07-3d.png) · [图集](renders/miner07-blender.png) |
| 14 | [液压双推进器](blender/parts/body14.blend) | [三层齿冠](blender/parts/drill14.blend) | [14](blender/miner14.blend) | [GIF](renders/miner14-blender.gif) · [斜视](renders/miner14-3d.png) · [图集](renders/miner14-blender.png) |

### 材质与灯光

两艘船共用 [finishes.py](blender/finishes.py) 的材质节点生成逻辑。装甲倒角使用单独的磨损材质，螺钉周边的油渍和锈斑保存在机身中。车削表面的纹路使用部件局部坐标；旋转体的纹理对称数与动画相同（07 为 4，14 为 5）。舱窗后有独立的仪表和背光。冷暖轮廓灯在 [shipkit.py](blender/shipkit.py) 的 `studio()` 中设置。

### Blender 尾焰实验

[blender-thrust23.py](blender/blender_thrust23.py) 是独立的 Blender 尾焰工程。它把外焰、内焰、蓝白核心和青蓝粒子分别建成可编辑对象，生成透明 448×224、24 帧序列；[pack_thrust23.py](blender/pack_thrust23.py) 可将渲染帧打包为图集和 GIF。当前工程用于和 2D 参考方案比较，挂点仍使用 `rocket-thrust23.json` 的协议。

### 外部火焰素材

[flamethrower_emitter.blend](blender/parts/flamethrower_emitter.blend) 是从特效合集工程中独立提取的 `火焰发射器` 素材。它保留了 `FlamethrowerEmitter`、`FlamethrowerFX` 和 `火焰发射器` 对象，以及 Geometry Nodes、`Fire1 6x6` / `Spark` 材质和原有动画。该文件是素材库文件，打开时不包含原工程的相机、灯光和其他场景；在整船工程中使用 Blender 的“追加”功能导入对象或集合即可。原始特效合集 `.blend` 未被修改。

查看完整材质效果请在整船工程中用 F12 渲染。打开工程时的实体视图只展示基础色和几何形状。[07 前后对比](renders/miner07-finish.png) · [14 前后对比](renders/miner14-finish.png) · [四种装配预览](renders/miner-assemblies.png)

### 机身与钻头装配

先机身、后钻头。例如 [07 机身 + 14 钻头](blender/miner07-14.blend) 和 [14 机身 + 07 钻头](blender/miner14-07.blend)。在 `tools` 目录运行：

```powershell
$blender = 'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe'
& $blender -b --factory-startup --python-exit-code 1 -P blender/assemble.py -- 07 14
```

这会读取 `parts/body07.blend` 的 `Body07` 和 `parts/drill14.blend` 的 `Drill14` 集合，覆盖 `blender/miner07-14.blend`。同号组合只保留一个编号。整船保存两个部件的本地副本；修改部件文件后需重新装配，整船中手改的内容请先另存。也可在 Blender 内直接追加这两个集合到同一场景，保持原坐标。

**接口 TS1**（见 [shipkit.py](blender/shipkit.py)）：

- 根空物体 `BodyNN | Mount`、`DrillNN | Mount` 都位于世界原点，旋转为零、缩放为 1。局部 +X 指向钻尖，+Z 朝上。机身含固定轴环在 X ≤ 0，钻头含转子在 X ≥ 0，端面在 X = 0 对齐。
- 连接圆柱名义半径 1.22 Blender 单位，外缘允许倒角。顶层集合自定义属性 `mount = TS1`、`radius = 1.22`。脚本采用 100 设计单位 = 1 Blender 单位，横坐标 310 映射到接口原点。
- 钻头的 `DRILL | X rotation` 独立驱动旋转。时间轴 1–24 帧，50 fps，第 25 帧为下个循环起点。07 每循环转 90°，14 转 72°。14 同一圈的 10 齿共用网格。

### RX 9070 动画渲染

工程已开启 GPU Compute、GPU 降噪和 Persistent Data，使用 32 采样、4 次反弹。HIP 设备和 HIP RT 属于 Blender 偏好设置。以下命令在 `tools` 目录运行，仅为本次后台渲染选择 RX 9070、关闭 HIP RT，保留用户的全局偏好。重新渲染会覆盖 `blender/frames` 中同名的 24 帧。

```powershell
& 'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe' -b --factory-startup blender/miner14.blend --python-exit-code 1 -P blender/rx9070.py -a
python blender/pack.py --ship 14
```

其他组合同时替换工程文件名中的编号和 `--ship` 参数，例如 `07`、`07-14`。打包使用装有 Pillow 的 Python，按行输出 4 列 × 6 行透明图集和 GIF，每帧 704×368、20 毫秒。打包器逐帧检查四边至少有 8 像素全透明留白供描边使用，不做 extrude。

装配 07 钻头时，相机以帧中心为基准将整船等比缩至 80%，为四头螺旋刃的整个旋转周期留出空间。游戏用 `ship.cpp` 的 `atlasScale` 还原比例，碰撞和尾焰仍按原设计坐标计算。07 号单推进器在图集中的挂点为 `(88, 184)`，对应原设计坐标 `(22, 184)`。

在界面中复现：编辑 → 偏好设置 → 系统 → Cycles 渲染设备 → HIP，只勾选 RX 9070，关闭 HIP RT。该选择来自 704×368 钻头动画的实测，其他场景可单独对比。

### 重新建模

以下命令从 `tools` 目录运行，**会覆盖相应型号的两个部件及同号整船工程**。保留手工修改时只运行装配或渲染命令。

```powershell
& 'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe' -b --factory-startup --python-exit-code 1 -P blender/miner07.py
& 'C:\Program Files\Blender Foundation\Blender 5.3\blender.exe' -b --factory-startup --python-exit-code 1 -P blender/miner14.py
```

## 早期 Python 版（原画船身与三维钻头）

在本目录使用装有 NumPy 和 Pillow 的 Python 运行：

```powershell
python miner-silhouette.py   # 重画比例草图
python spin14.py             # 四个旋转角度的对照图 m14-test.png
python spin14.py render      # 重新生成 miner-14-spin.gif 和 miner-14-spin.png
```

脚本按自身位置查找文件。`spin14.py` 直接从 `concepts/miners-13-18.png` 裁出 14 号，保留原画船身，用 `tooth()`、`cylinder()` 和 `frame()` 定义并渲染钻头。单独裁图供建模时参考，修改它不会影响渲染。

透明图集按行排列，4 列 × 6 行，每帧 704 × 368 像素，预览每帧 20 毫秒。重新渲染会覆盖同名输出。
