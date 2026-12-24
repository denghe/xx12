# Terra

Terra 是基于 xx12 的可破坏地形示例。地图为 **38,400 × 16,000 格**，每格逻辑尺寸仍为 16 × 16 像素，默认以 32 × 32 像素显示。离线图集使用 64 × 64 像素素材，包含岩层、铜铁银金、稀有金属、宝石、晶体和晶洞等 64 种配色材料。

## 操作

- 按住右键拖动地图，滚轮围绕指针缩放，`Home` 恢复初始视角。
- 左键挖掉黄色方框内的地形，按住拖动可连续挖掘。挖掘时方框变橙，靠近地图边缘时自动裁剪。远景下若方框太小，会额外显示定位圆环。
- `+` / `-` 调整范围，支持主键盘 `=` / `-` 和小键盘 `+` / `-`。默认 3 × 3，每次边长增减 2 格，范围为 1 × 1 到 63 × 63。左下角显示当前尺寸。
- `F5` 立即保存，`Esc` 保存并退出。程序每 5 秒自动保存修改过的区块。
- `Del` 用新种子重建同尺寸地图，并回到新地图的初始视角。**单按即触发，重建成功会覆盖当前存档和挖掘记录。** 重建期间重复按键无效，退出会等待重建完成。

## 存档与渲染

首次运行生成完整世界，之后从 `%LOCALAPPDATA%\xx12\Terra\world-2026` 读取。用 `--world "D:\Terra\test"` 指定另一个目录，空目录会生成同一种子的独立世界。请勿同时用多个实例编辑同一个目录。存档使用 LMDB 事务，每块单独用 Zstd 压缩；压缩阶段使用多线程，LMDB 写入仍在单个事务中完成。按 `Del` 重建时，新世界先写入临时目录，成功后切换，旧世界保留在同路径的 `.backup` 目录中。

CPU 常驻 150 × 63 个 256 × 256 的区块（末行有效高度 128 格），每格 1 字节，含填充约 591 MiB。地形 ID 范围为 0～255，当前生成器使用 64 个 ID。存档只记录逻辑地形；挖掘后根据四邻格重新计算边缘，跨区块同样生效。

近景使用 `Shader_TiledEx`，只上传可见区块，保留相邻区块缓存。图集为运行目录中的 `terra.bc6h`，由 `terra_atlas.exe` 离线生成，含 16 种边缘组合和 8 个外观变体，并提供 64、32、16、8、4 像素级别。BC6H 使用三通道 UF16 HDR 数据，晶体高光会保留超过 1.0 的亮度；它没有 alpha，天空索引使用透明越界值。远景切换为 16 × 16 格平均色缩略图，挖掘仍按原始格子计算。

## 复用 Shader_TiledEx

```cpp
// 初始化：indices 为按行排列的 uint16_t 数组，w、h 为格数。
auto map = xx::LoadTiledTextureEx(indices, w, h);
// 数据改变时在 Update 中更新整张索引纹理。
map.texture.Upload(indices, w * sizeof(uint16_t));
// Draw 中提交；center 是缩放前的地图中心，tileSize 是图集单格的像素宽高。
TiledEx().Alloc(&atlas, &map)->Fill(center, zoom, tileSize);
```

图集从左上角开始逐行编号，索引为 `行号 × 每行格数 + 列号`，范围为 0～65535。使用紧密排列、无间隔的整像素格子，可为长方形。第 0 格是普通贴图，超过图集容量的索引显示为透明。原 `Tiled()` 仍使用 8 位索引和 8 位颜色乘数。`Shader_TiledEx` 还支持在实例数据中指定整级 mip，适合离线准备的 tile-aligned 图集。

## 构建

在仓库根目录构建（Windows、MSVC x64）：

```powershell
cmake -S . -B build -DXX12_BUILD_EXAMPLES=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target terra -j 8
```

构建 `terra` 时会先生成 `terra_atlas.exe`，再在两个程序旁生成 `terra.bc6h`。如果只修改贴图生成器，可以单独运行 `terra_atlas.exe [output.bc6h]`。

Visual Studio 构建产物为 `build/examples/terra/Release/terra.exe`，单配置 Ninja 构建产物为 `build/examples/terra/terra.exe`。默认持续运行，自动测试可传入 `--seconds 2`，从世界就绪时开始计时。
