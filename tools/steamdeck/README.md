# Steam Deck 远程调试 terra_star 记录（2026-12-25）

本文记录：如何从 Windows 通过 SSH 连上 Steam Deck（SteamOS 3.9 / 内核 7.2.15-valve）、如何定位非 Steam 快捷方式的前缀与存档目录、以及如何在 Steam Deck 屏幕上把 `terra_star.exe` 成功跑起来。

同目录附带两个可直接复用的脚本：`rsh.ps1`（远程执行一条 bash 命令）、`askpass.cmd`（SSH 密码应答）。

---

## 1. 设备与连接参数

| 项 | 值 |
|---|---|
| IP / 端口 | `10.0.0.206` / `22` |
| 用户 / 密码 | `deck` / `asd`（用户提供，明文） |
| 本地 SSH | Windows 自带 OpenSSH 9.5p2（无 paramiko / plink） |
| Deck 主机名 | `steamdeck` |
| 系统 | SteamOS 3.9，内核 `7.2.15-valve`，当前为**游戏模式**（gamescope-wayland 会话） |

### 1.1 登录方式：SSH_ASKPASS（免交互输密码）

`askpass.cmd`：

```bat
@echo off
echo asd
```

`rsh.ps1`：

```powershell
param([Parameter(Mandatory = $true)][string]$RemoteCommand)
$dir = Split-Path -Parent $MyInvocation.MyCommand.Path
$env:SSH_ASKPASS = Join-Path $dir 'askpass.cmd'
$env:SSH_ASKPASS_REQUIRE = 'force'
$env:DISPLAY = 'localhost:0'
& ssh -o StrictHostKeyChecking=no -o UserKnownHostsFile=NUL -o PreferredAuthentications=password -o PubkeyAuthentication=no -o NumberOfPasswordPrompts=1 -o ConnectTimeout=10 deck@10.0.0.206 $RemoteCommand
exit $LASTEXITCODE
```

用法（在 PowerShell 里）：

```powershell
$rsh = 'C:\Codes\xx12\tools\steamdeck\rsh.ps1'
& $rsh 'export PATH=/usr/bin:/bin:/usr/sbin:/sbin:$PATH; uname -a'
```

要点：

- `SSH_ASKPASS_REQUIRE=force` 必须设，否则 ssh 不走 askpass（没有 tty 时）。
- **远端非交互 bash 的 PATH 缺 `/usr/bin`**（连 `hostname` 都找不到），每条命令开头都要 `export PATH=/usr/bin:/bin:/usr/sbin:/sbin:$PATH`。
- `UserKnownHostsFile=NUL` 跳过 known_hosts 写入（首次连接会有 Warning，可忽略）。
- scp 拉文件同理：设好 `SSH_ASKPASS` / `SSH_ASKPASS_REQUIRE=force` / `DISPLAY=localhost:0`，再用 `scp -o ... deck@10.0.0.206:/tmp/xxx 本地路径`。

---

## 2. 定位非 Steam 快捷方式：AppID / 前缀 / 存档目录

### 2.1 AppID（= compatdata 文件夹名）

- `~/.local/share/Steam/steamapps/compatdata/` 里最近修改的目录是 **`2868873971`**（Dec 25 15:53）。
- 在 `~/.local/share/Steam/userdata/298676141/config/shortcuts.vdf` 里找到该条目：
  - `AppName`: `terra_star.exe`
  - `Exe`: `"/home/deck/Documents/terra_star/terra_star.exe"`
  - `StartDir`: `/home/deck/Documents/terra_star/`
  - `appid` 字段的 4 字节小端 `f3 8a ff aa` = `0xAAFF8AF3` = **2868873971**，与 compatdata 目录名一致。
- 结论：**非 Steam 快捷方式的 AppID 就是 shortcuts.vdf 里的 uint32，它同时是 compatdata 目录名**。它**不能**用于 `steam -applaunch`（会被当成商店 AppID 解析到 721390323，失败 `AppError_9`）；`steam steam://rungameid/2868873971` 从 SSH 调也只会记日志不启动。

### 2.2 关键路径

| 内容 | 路径 |
|---|---|
| compatdata | `~/.local/share/Steam/steamapps/compatdata/2868873971/` |
| 前缀 | `~/.local/share/Steam/steamapps/compatdata/2868873971/pfx` |
| 使用的 Proton | `~/.local/share/Steam/steamapps/compatdata/2868873971/version` = `11.0-100` → `~/.local/share/Steam/steamapps/common/Proton 11.0/proton` |
| 存档目录 | `.../pfx/drive_c/users/steamuser/AppData/Local/xx12/TerraStar/world-65536/`（`data.mdb`、`lock.mdb`） |
| 备份目录 | 同级 `world-65536.backup/`（`data.mdb`、`.terra_star`） |
| 程序目录 | `~/Documents/terra_star/`：`terra_star.exe`、`terra_star.bc6h`（45,072,416 B）、`vkd3d-proton.cache` |
| 着色器缓存 | 无：`terra_star-amd-cache-*` 隔离目录只给原生 Windows AMD 驱动用；Wine/Proton 下已跳过（见第 6 节），着色器缓存由同目录 `vkd3d-proton.cache` 管理 |

### 2.3 判断"新 exe 已经在 Deck 上跑通"的证据

- `world-65536/data.mdb`：逻辑大小 **3,221,225,472（正好 3 GiB，等于 mapsize）**，是 Wine 兼容分支 `CreateFileMapping(mapsize)` 扩出来的稀疏文件；`du` 实际占用仅 **112 MB**（旧版失败时会停在 8,192 B）。
- `world-65536.backup/data.mdb`：**92,332,032 B**，mtime 17:35:15 —— 说明按过 Del 重建（`mdb_env_copy2` 拷出备份再 drop 重建），open/写/存/备份整条链路正常。
- `terra_star.exe` 内含 `wine_get_version` 字符串（确认是打了 Wine 分支的构建），大小 2,146,304 B。
- Steam 日志 `~/.local/share/Steam/logs/console_log.txt` 里 17:34:46 `Game process added : AppID 2868873971`，17:35:48 `Game process removed` —— 用户从 Steam UI 正常启动过一次。

---

## 3. 在 Deck 屏幕上把 exe 跑起来

### 3.1 显示环境（游戏模式）

从 Steam 主进程 `/proc/<pid>/environ` 读到的（游戏模式下是 gamescope 的 Xwayland）：

```
DISPLAY=:0
XAUTHORITY=/run/user/1000/xauth_WecSiG
WAYLAND_DISPLAY=wayland-0
XDG_RUNTIME_DIR=/run/user/1000
```

另有 `DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus` 用于 `systemctl --user` / `systemd-run --user`。
`XAUTHORITY` 文件名可能随会话变化，用前从 Steam 进程 environ 里现取：`tr '\0' '\n' < /proc/$(pgrep -u deck -f "steamrt64/steam " | head -1)/environ | grep -E "DISPLAY|XAUTHORITY"`。

### 3.2 失败过的三种方式（别再用）

| 方式 | 现象 |
|---|---|
| `steam steam://rungameid/2868873971`（带 DISPLAY 等环境变量） | console_log 只出现 `ExecuteSteamURL`，没有 `Game process added`，游戏不启动 |
| `steam -applaunch 2868873971` | 被解析成 AppID 721390323 → `LaunchApp failed with AppError_9` → 屏幕弹窗 **"游戏配置文件不可用"**（这个弹窗就是它留下的，和游戏无关） |
| SSH 里 `nohup ... &` 或 `setsid ... &` 起 Proton | 会话断开（或几十秒后）进程被 systemd 会话 scope 回收，`ps` 里消失 |

### 3.3 成功方式：`systemd-run --user` 起独立 transient 单元

先设 `XDG_RUNTIME_DIR=/run/user/1000`、`DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus`，然后：

```bash
export PATH=/usr/bin:/bin:/usr/sbin:/sbin:$PATH
export XDG_RUNTIME_DIR=/run/user/1000
export DBUS_SESSION_BUS_ADDRESS=unix:path=/run/user/1000/bus

systemd-run --user --unit=terra-star-demo --collect --property=Type=simple \
  --property=StandardOutput=file:/tmp/ts_svc.log \
  --property=StandardError=file:/tmp/ts_svc.log \
  --working-directory=/home/deck/Documents/terra_star \
  --setenv=DISPLAY=:0 \
  --setenv=XAUTHORITY=/run/user/1000/xauth_WecSiG \
  --setenv=WAYLAND_DISPLAY=wayland-0 \
  --setenv=XDG_RUNTIME_DIR=/run/user/1000 \
  --setenv=STEAM_COMPAT_CLIENT_INSTALL_PATH=/home/deck/.local/share/Steam \
  --setenv=STEAM_COMPAT_DATA_PATH=/home/deck/.local/share/Steam/steamapps/compatdata/2868873971 \
  --setenv=STEAM_COMPAT_APP_ID=2868873971 \
  "/home/deck/.local/share/Steam/steamapps/common/Proton 11.0/proton" run ./terra_star.exe
```

要点：

- 本质就是 `proton run ./terra_star.exe` + 三个 `STEAM_COMPAT_*` 环境变量 + Deck 游戏模式的 `DISPLAY=:0`，只是外面套了 `systemd-run --user` 让它脱离 SSH 会话生命周期。
- 单元名固定 `terra-star-demo`；`--collect` 让单元退出后自动清理。
- proton stdout 里有两行无害输出：`Proton: Error while copying to ".../system32/amdxcffx64.dll": No such file or directory` 和 `ntsync: up and running.`。
- 直接走 Proton 不会经过 Steam（无覆盖层、无手柄配置），只是验证/演示用；玩家正常入口仍是从 Steam 界面点 `terra_star.exe` 快捷方式。

### 3.4 验证（SSH 内）

```bash
export PATH=/usr/bin:/bin:/usr/sbin:/sbin:$PATH
export XDG_RUNTIME_DIR=/run/user/1000 DISPLAY=:0 XAUTHORITY=/run/user/1000/xauth_WecSiG

ps -eo pid,etimes,stat,args | grep terra_star.exe | grep -v grep     # 进程存活（含 python3 .../proton run）
systemctl --user is-active terra-star-demo                            # active
xdotool search --name "terra"                                         # 窗口 id
xdotool getactivewindow getwindowname   # "Terra Star  |  65536 × 65536 格  |  左键圆形挖掘 · 右键平移 · 滚轮缩放 · +/- 调半径（长按加速） · F5 保存 · Del 重建星域 · Esc 退出"
xwininfo -id <id> | grep -E "Width|Height|Map State"                  # 1280x718，IsViewable，位于 (0,28)
```

截图注意：`ffmpeg -f x11grab -video_size 1280x800 -i :0 ...` 抓出来是全黑（游戏模式 gamescope 直接合成到 DRM，不走 X），**不能用 X11 截图验证画面**，只能看 xdotool/xwininfo + 人在 Deck 屏幕前确认。

### 3.5 停止

```bash
systemctl --user stop terra-star-demo
```

或在游戏窗口里按 Esc。

---

## 4. 速查

```powershell
# 本机：执行任意远程命令
& 'C:\Codes\xx12\tools\steamdeck\rsh.ps1' 'export PATH=/usr/bin:/bin:/usr/sbin:/sbin:$PATH; <cmd>'
```

- 存档：`~/.local/share/Steam/steamapps/compatdata/2868873971/pfx/drive_c/users/steamuser/AppData/Local/xx12/TerraStar/world-65536/`
- 清空存档重来：删掉 `TerraStar/world-65536` 和 `TerraStar/world-65536.backup` 即可
- 3 GiB 的 `data.mdb` 是稀疏文件（实占 ~112 MB），正常现象，不要被吓到

---

## 5. 日志功能在 Deck 上的排查与修复（quill 的 Wine 兼容）

### 5.1 现象

`~/Documents/terra_star/` 下从来没有 `terra_star.exe.log`；即便在 Deck 上故意让引擎报错（触发 `XX_LOG_WARN`）也没有任何日志文件 → **日志在 Wine/Proton 下是静默失效的**。

### 5.2 定位过程

1. 最小复现程序（`logtest.exe`：`xx::LogInit()` + `LogMessage(Info/Warning)` + `LogError` + `LogShutdown()`，源码用的就是 `src/xx_log.cpp`）：
   - Windows 本机：生成 `logtest.exe.log`，三行齐全；
   - Deck + `proton run`：exit 0，但**不生成任何文件**。
2. 再用直连 quill 的探针 `qtest.exe`（每步写 `diag.txt`），Deck 上拿到关键异常：
   ```
   backend start ok, is_running=1
   plain sink threw: Cannot query file sink directory case sensitivity. GetLastError: 120
   ```
   `120 = ERROR_CALL_NOT_IMPLEMENTED`（Wine 没实现 `FileCaseSensitiveInfo` 查询）。

### 5.3 根因

`quill/include/quill/sinks/FileSink.h` 的 `FileSink::_file_sink_id()`（`_WIN32` 分支）对日志所在目录调
`GetFileInformationByHandleEx(handle, (FILE_INFO_BY_HANDLE_CLASS)23 /*FileCaseSensitiveInfo*/, ...)`；
Wine 返回 `ERROR_CALL_NOT_IMPLEMENTED (120)`，而 quill 只容忍 `ERROR_INVALID_PARAMETER / ERROR_NOT_SUPPORTED / ERROR_INVALID_FUNCTION`，于是抛 `QuillError`。
`src/xx_log.cpp` 的 `OpenLogger()` 是 `catch (...) { return nullptr; }`，`gLogger` 变成空 → 之后所有 `LogMessage`/`LogError` 都是 no-op，且没有任何提示。

### 5.4 修复

`quill/include/quill/sinks/FileSink.h` 的 `_file_sink_id()` 容忍列表加上 `ERROR_CALL_NOT_IMPLEMENTED`，让它和其它"不支持该查询"的错误码一样走大小写不敏感回退。

- quill 子模块的 origin 已换成 fork：`https://github.com/denghe/quill.git`（父仓库 `.gitmodules` 与 `.git/config` 同步改好）。fork 的 master 先快进到最新上游 `405fcac6`，再把补丁提交为 `6de73735`（"Treat ERROR_CALL_NOT_IMPLEMENTED as an unsupported case-sensitivity query (Wine)"）并已推送到 `denghe/quill` 的 master。
- 父仓库里 `.gitmodules`（url 改动）和 `quill`（子模块指针 20325101 → 6de73735）处于已修改未提交状态，可直接和 terra_star 的改动一起提交。

验证：

- 重编 `logtest.exe` 后在 Deck 上运行，`logtest.exe.log` 三行输出与 Windows 完全一致（`log info` / `log warning` / `[时间] ERROR [logtest.cpp:42] ...`）；`qtest_plain.log` 也正常写出。
- 重编 terra_star（`build` 与 `build\terra-star-standalone`）并分两轮上传到 Deck：
  - 第一轮仅含 quill 修复（2,147,840 B，SHA256 `4F9BE1B4…B6E8`）。端到端触发：临时 `chmod 444` 两个 `terra-star-amd-cache-*/xx12.lock` + `chmod 555` `AppData/Local/xx12` 目录，跑 `terra_star.exe --world /tmp/ts_logverify --seconds 3`，随后恢复权限。结果 exe 同目录生成 `terra_star.exe.log`，内容：
    ```
    Cannot isolate AMD shader cache: create_directory: Access denied.: "C:\users\steamuser\AppData\Local\xx12\terra_star-amd-cache-ed6008efe73f2076"
    ```
    这行只是该测试人为造出的警告；测后权限恢复，测试残留的日志和 `terra_star-amd-cache-*` 目录均已清理。
  - 第二轮 = 当前 Deck 上的 `~/Documents/terra_star/terra_star.exe`：含 quill 修复 + Wine 跳过 AMD shader cache 隔离（2,148,352 B，SHA256 `4318CA6563008832EAB67D2D45B54A1D2CA8825EE37663EE626BB3F862A98C1F`）；更早的旧 exe 仍备份在 `terra_star.exe.old-531bb5`。
- 第二轮在 Deck 上验证（见第 6 节）：正常跑与 `chmod 555 xx12` 跑都 exit 0，`AppData/Local/xx12` 下只剩 `TerraStar`，exe 目录不产生 `terra_star.exe.log`。
- Windows 隐藏桌面冒烟：新 exe `--seconds 3 --world <tmp>` exit 0；正常无日志时不产生 `.log` 文件（LazyFileSink 语义未变）。

### 5.5 日志行为备忘

- 文件路径：exe 同目录 `<exe 文件名>.log`（这里是 `~/Documents/terra_star/terra_star.exe.log`），追加写，**只有产生日志记录时才创建/写入**（`LazyFileSink`，老版本遗留的 0 字节文件会被清理）。
- `XX_LOG_WARN/INFO/...`（`LogMessage`）写文件时是纯 `%(message)` 文本，不带时间戳；`XX_LOG_ERROR`（`LogError`）那行自带 `[YYYY-MM-DD HH:MM:SS.mmm] ERROR [file:line]` 前缀，同时 `fwrite` 到 stderr 并写入游戏内控制台。
- terra_star 的存档异常（“无法打开星域 / 保存失败”等）走的是 `CoutN(e.what())` → `printf` + 游戏内控制台，**不写** `terra_star.exe.log`；而且用 `proton run` 直启时子进程 stdout 不会出现在 proton 的 stdout 里（抓不到），这类信息要在游戏里按 `Ctrl+Shift+Tab` 看内置控制台。
- 复现/探针工程放在会话 workspace 的 `agents\m_0cwrHSx1bYn\logtest\`（`logtest.cpp`、`qtest.cpp`、`build.cmd`、`qbuild.cmd`，在 Windows 上用 MSVC 编译）。

---

## 6. Wine/Proton 下跳过 AMD 着色器缓存隔离目录

### 6.1 背景

`src/xx_dx12.cpp` 的 `AmdShaderCache`（`src/xx_dx12.h` 里 `isolateAmdShaderCache{true}`，调用点在创建 DX12 设备处 `adapter.VendorId == 0x1002 && config.isolateAmdShaderCache`）原本只针对原生 Windows AMD 驱动：给每个 exe 在 `%LOCALAPPDATA%\xx12\` 下建 `terra_star-amd-cache-<16位随机hex>\` + `xx12.lock` 独占锁并设环境变量 `AMD_SHADER_DISK_CACHE_PATH`，避免多个 exe 抢驱动级 DxcCache 槽位。

在 Wine/Proton（Steam Deck 是 AMD APU + vkd3d-proton）下该环境变量没有任何作用，着色器缓存由 vkd3d-proton 自己写到 `~/Documents/terra_star/vkd3d-proton.cache`；原逻辑只会在 Wine 前缀里堆无用目录，若目录出问题还会在启动时打 `Cannot isolate AMD shader cache: ...` 警告。

### 6.2 改动

`AmdShaderCache::Init()` 开头加运行时检测并早退：

```cpp
// AMD_SHADER_DISK_CACHE_PATH only matters to the native Windows AMD driver.
// Under Wine/Proton (e.g. Steam Deck) vkd3d-proton manages the shader cache,
// so skip creating a per-instance directory inside the prefix.
if (auto nt = GetModuleHandleW(L"ntdll.dll"); nt && GetProcAddress(nt, "wine_get_version")) return;
```

- 用 `ntdll!wine_get_version` 是否导出来识别 Wine/Proton（不依赖某个特定设备/环境变量，覆盖所有 Wine/Proton 场景；原生 Windows 的 `ntdll.dll` 没有这个导出，行为完全不变，照旧建隔离目录）。
- `README.md` / `README.zh-CN.md` 对应段落同步补充了"Wine/Proton 下跳过该逻辑，缓存交给 vkd3d-proton 管理"。

### 6.3 验证

- Windows（原生路径不受影响）：先把 `%LOCALAPPDATA%\xx12\terra_star-amd-cache-*` 临时挪走再跑新 exe，冒烟 exit 0，并新生成 `terra_star-amd-cache-4005f19663d8f794\` → 原生 Windows 仍走隔离逻辑；随后把旧目录挪回。
- Deck（新 exe 2,148,352 B，SHA256 `4318CA65…8C1F`，已覆盖 `~/Documents/terra_star/terra_star.exe`）：先清掉旧的 `terra_star-amd-cache-*` 目录和测试遗留的 `terra_star.exe.log`，再跑两次：
  1. 正常：`proton run ./terra_star.exe --world /tmp/ts_nocache --seconds 3` → exit 0；`AppData/Local/xx12` 下只有 `TerraStar`，exe 目录没有 `.log`；
  2. `chmod 555 AppData/Local/xx12`（旧版在这种情况下会打 `Cannot isolate AMD shader cache` 并写日志）→ exit 0，同样没有新目录、没有 `.log`。
  测后已恢复目录权限 755 并删除 `/tmp/ts_nocache*`。