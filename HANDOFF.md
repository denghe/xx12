# Robokill 中文语音交接

## 1. 当前总目标与验收标准

在 `examples/robokill_gpt63/` 的中英双语版本中为英语对白提供中文试配，保持无线电音色、警报风格与游戏时序，英文模式沿用原声。15 条配音已接入，现有自动化验收通过。

## 2. 已完成改动清单

- `examples/robokill_gpt63/game.cpp` 的 `Game::LoadSound` 在中文模式优先解码同名 `zh/` 音频，失败时逐条回退，开启 `--trace-input` 时用 `AudioLog` 记录中文文件。第二关 `kCommTexts` 的最后一行改成通讯受干扰后机器人插话的中文内容。
- `examples/robokill_gpt63/assets/sounds/zh/` 新增 `Quest_1_Quest_1_embed.opus` 至 `Quest_10_Quest_10_embed.opus`、`missionComplete_missionComplete_embed.opus`、`levelUp_levelUp_embed.opus`、`pickupKey_pickupKey_embed.opus`、`shieldsLow_shieldsLow_embed.opus` 和 `shieldsCritical_shieldsCritical_embed.opus`。本机用 Qwen3-TTS 参考本项目已有录音生成。第二关保留干扰，第七关用清楚的求救版。外星语保留。
- `examples/robokill_gpt63/README.md` 更新语言选择、配音覆盖和回退说明。未动引擎与原声，也未提交上次会话的界面汉化。
- 试听为 `build/robo_voice/中文配音试听.wav`。独立程序为 `build/robo_voice/game/examples/robokill_gpt63/Release/robokill_gpt63.exe`。

## 3. 已运行验证与真实结果

- 默认目录的 `cmake --build build --config Release --target robokill_gpt63` 首次链接失败，报 `LINK : fatal error LNK1104: 无法打开文件“C:\Users\wzhengsen\Repos\xx12\build\examples\robokill_gpt63\Release\robokill_gpt63.exe”`。该程序正由用户运行，保留进程。
- `cmake -S . -B build/robo_voice/game -G "Visual Studio 18 2026" -A x64` 和 `cmake --build build/robo_voice/game --config Release --target robokill_gpt63 --parallel 4` 成功。独立目录已同步最终音频并逐个核对哈希。
- 从 `build/robo_voice` 运行 `./py/python.exe -X utf8 validate.py` 通过。15 条都是 24 kbps CBR Opus，与原声的相对响度差绝对值小于 0.5 LU，十关时长均小于对应通讯窗口。用本地 Whisper 识别复核并挑选版本，部分同音词识别有差异，没有人工听感确认。
- 同目录 `python -X utf8 verify.py` 通过。隐藏桌面下验证十关第 40 tick 播放、跳过、第二关自动结束、系统默认及 zh、zh-CN、en、资源缺失或损坏回退。日志为 `checked.log`、`validation.log`。测试使用 headless 事件和真实解码，未验证音响输出。`git diff --check` 通过。

## 4. 未完成事项与下一步第一条指令

1. 中文试配已经交付。若要更新默认构建产物，先执行 `Get-Process -Name robokill_gpt63 -ErrorAction SilentlyContinue`。不要结束用户游戏。
2. 默认程序退出后执行 `cmake --build build --config Release --target robokill_gpt63 --parallel 4`。独立版本可直接使用。
3. 听感可用试听文件复核。可按需清理 `build/robo_voice/` 中的临时模型与依赖，保留试听与独立游戏。自动审批拒绝了含批量清理的命令，提示 `blocked by policy`，临时依赖尚在。

## 5. 关键约束与已排雷结论

不要覆盖上次会话未提交的中英文界面、字体、图片等修改。临时文件放 build，GUI 测试用 CreateDesktopW 隐藏桌面。不要更改通讯窗口计时。不要直接覆盖运行中的旧程序。最终第七关由 `choose.py` 选择，直接重跑临时 `render.py` 会改变该条选择。运行时不依赖语音模型。
