# Terra

基于 xx12 的二维地形浏览示例。按住鼠标左键拖动地图，滚轮围绕指针缩放，`Home` 回到初始视角，`Esc` 退出。

地图为 768 × 320 格，每格 16 × 16 像素。地表的草色是泥土贴图的一部分。地下有洞穴和四种矿脉：铜（橙红）、铁（蓝灰）、银（亮白）、金（金黄）。所有贴图和地形在启动时生成，无需外部素材。修改 `main.cpp` 中 `terrain.Generate(2026)` 的种子可生成另一张地图。

在仓库根目录构建（Windows、MSVC x64）：

```powershell
cmake -S . -B build -DXX12_BUILD_EXAMPLES=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target terra -j 8
```

Visual Studio 构建产物为 `build/examples/terra/Release/terra.exe`，单配置 Ninja 构建产物为 `build/examples/terra/terra.exe`。默认持续运行，自动测试可传入 `--seconds 2`。
