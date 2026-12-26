# Terra Star Ship 当前交接

## 1. 当前总目标与验收标准

启动后进入场景菜单，可进入尾焰调节场景或挖矿场景。调节场景左侧有参数面板，右侧约三分之二区域实时展示尾焰。Save 持久化参数，Restore 恢复上次 Save，Cancel 和 ESC 执行 Restore 后返回上一级。挖矿场景使用已保存尾焰参数。

## 2. 已完成改动清单

- `examples/terra_star_ship/main.cpp`
  - 新增 Menu、Exhaust、Mining 三个场景状态。
  - 新增开始菜单、尾焰调节面板、实时预览、滑条拖动和 Save/Cancel/Restore/ESC 逻辑。
  - 参数保存到世界目录上一级的 `exhaust-settings.txt`，使用无空格键名。
  - `--seconds` 仍自动进入挖矿场景，便于隐藏桌面冒烟测试。
- `examples/terra_star_ship/ship.h`、`ship.cpp`
  - 新增 `ExhaustTuning` 和 `ExhaustParams`。
  - 飞船绘制和尾焰预览使用保存的调节参数。
- `examples/terra_star_ship/exhaust.hlsl`
  - 暴露长度、宽度、扩散、尾端淡出、噪声、锐度、柔光、圆润度和透明度参数。
  - 尾端淡出结束值限制在四边形末端以内，减少硬截断。
- `examples/terra_star_ship/view.h`、`view.cpp`
  - 拆出星空背景和尾焰绘制接口，供调节场景复用。
- `examples/terra_star_ship/README.md`
  - 更新场景菜单、尾焰调节和挖矿操作说明。

## 3. 已运行验证与真实结果

- `cmake --build build --config Release --target terra_star_ship terra_star_ship_tests -j 8` 成功。
- `build/examples/terra_star_ship/Release/terra_star_ship_tests.exe` 通过，输出 `PASS steering, throttle, diagonal motion and swept tile collision`。
- `python build/ship07-hidden.py build/examples/terra_star_ship/Release/terra_star_ship.exe build/ship07-menu-smoke-final2` 在隔离隐藏桌面运行成功，退出码 0。
- `git diff --check` 无格式错误。Git 仅提示现有文件的 LF/CRLF 转换警告。
- 沙箱内 MSBuild 访问 Windows SDK 目录仍会失败，构建使用了授权的沙箱外命令。

## 4. 未完成事项与下一步第一条指令

当前没有已知编译或测试失败。若继续微调视觉，先运行 `cmake --build build --config Release --target terra_star_ship -j 8`，再在尾焰调节场景拖动 `Width`、`Flare`、`Fade start`、`Fade end` 和 `Tip round`。

## 5. 关键约束与已排雷结论

- GUI 冒烟运行使用 `CreateDesktopW` 隔离桌面，不能操作用户前台窗口或鼠标。
- Draw 只提交绘制命令，场景和参数更新放在 Update、布局函数或设置函数。
- `ExhaustParams` 的 C++ 和 HLSL 常量缓冲布局为 80 字节，修改字段时需同步两边。
- 保存文件键名不能使用带空格的显示名称，当前使用独立的无空格 key。
