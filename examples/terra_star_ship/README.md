# Terra Star Ship

`terra_star` 的飞船驾驶版本。星域生成、存档和矿物图集沿用 Terra Star，地图中心会出现一艘占据两个格子的星际矿石钻头飞船。

## 操作

| 操作 | 功能 |
| --- | --- |
| `WASD` / 方向键 | 驾驶飞船，左摇杆也可驾驶 |
| 空格 / 手柄 `A` | 原地启动钻头 |
| 移动中 | 自动挖开飞船占据的两个格子和前方一格 |
| `Home` | 飞船回到地图中心并重新聚焦 |
| `右键拖动` / 滚轮 | 平移和缩放镜头 |
| `F5` / `Esc` | 保存，或保存并退出 |

飞船位置不写入星域存档。重新启动后会回到地图中心，挖掘内容会保留。

## 构建

在仓库根目录使用 Windows / MSVC x64：

```powershell
cmake -S . -B build -DXX12_BUILD_EXAMPLES=ON
cmake --build build --config Release --target terra_star_ship -j 8
```

也可以单独配置：

```powershell
cmake -S examples/terra_star_ship -B build/terra-star-ship-standalone
cmake --build build/terra-star-ship-standalone --config Release --target terra_star_ship
```

运行时将 `terra_star_ship.exe` 与 `terra_star_ship.bc6h` 放在一起。
