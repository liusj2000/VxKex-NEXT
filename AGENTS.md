# VxKex NEXT：AI 助手工作约定
## ⚠️ 最新会话任务（2026-10-24 记录，开始前必读）

- **当前状态与核心任务**：
  1. **pwsh 中文双写与黑屏闪退修复已部署**：修复 `01-Extended DLLs/KxBase/conansi.c` 中的 `WriteConsoleUnicodeText`，消除错误的宽字符双格单元写入；用户已运行新安装包部署完毕（`C:\Program Files\VxKex\Kex64\KxBase.dll` 校验通过）；
  2. **OpenCode 输入夹杂字母（`继s续`）与占位符错位根因查明并解决**：Win7 conhost 在 UTF-8 (65001) 下汉字仅按单列宽推进，导致覆盖占位符 `Ask ` 时遗漏 Col 1 的 `'s'`。彻底移除 Profile 中的强制 `chcp 65001`，恢复原生 CP936 确保双列宽对齐推进；
  3. **独立控制台方块乱码消除**：控制台从默认点阵字体切换为 Consolas 矢量字体即可完整渲染方块与框线；
  4. **InitializeDefaultDrives 报错根因**：VirtualBox 宿主机失效的 `tools` 共享挂载导致 `Y:` 盘报错，在虚拟机共享文件夹设置中删除 `tools` 即可彻底消除；
  5. **OpenCode 斜杠菜单偏离居中与重绘漂移解决**：用户实测确认，在恢复原生 CP936、禁用 `PSReadLine`、以及新版 `KxBase.dll` 生效的新终端中，按 `/` 展开菜单及按 `Esc` 退出后界面均严格居中稳定，无任何漂移与残影。详见 [`docx/OpenCode斜杠菜单显示偏离正中与界面重绘漂移排查解决-20261024.md`](docx/OpenCode斜杠菜单显示偏离正中与界面重绘漂移排查解决-20261024.md)；
  6. **OpenCode 会话输入框位置漂移与缺失修复**：在 `KxBase` 中实现 CPR 光标查询（`CSI 6n`）、视口滚动（`CSI S` / `CSI T`）和边缘重置（`CSI r`），解决 `split-footer` 模式下底栏错位及裸控制台按键问题。全量安装包 `D:\project\VxKex-NEXT\KexSetup_Release.exe`（SHA256: `7c774705a3bd44e602ecc79ebb959a917a54f4fda58c9bf2cb2444a2d27e212f`）构建完成，待部署验收。详见 [`docx/控制台VT光标查询与滚动支持设计-20261024.md`](docx/控制台VT光标查询与滚动支持设计-20261024.md)；
  7. **OpenCode 问答菜单上下键错乱、回车未提交与 VS Code 无反应查明并解决**：多选模式下回车设计为 `toggle` 勾选而非提交，按 `Tab` 切至 `Submit` 后回车方可提交；VS Code 上下键无反应因焦点处于 Submit 确认态（或终端面板失焦），按 `Tab` 或 `←` 可切回列表；pwsh 上下键错乱因普通缓冲区触底滚动截断光标回退导致，在 pwsh 中配置 `$env:OTUI_USE_ALTERNATE_SCREEN = "true"` 启用备用屏幕缓冲区即可 100% 根除。详见 [`docx/OpenCode问答菜单上下键错乱与回车提交问题排查解决-20261024.md`](docx/OpenCode问答菜单上下键错乱与回车提交问题排查解决-20261024.md)；
  8. **OpenCode 问答菜单移光标无高亮问题修复完成（待部署验收）**：定位根因为 OpenCode 依赖 SGR 38/48（`\x1b[38;2;...m` / `\x1b[48;2;...m` 及 `38;5;N` / `48;5;N`）渲染焦点行高亮色（如 `#fab283`），而原 `KxBase` 在 `conansi.c` 中直接丢弃了 SGR 38/48 并提前返回 `FALSE`。已在 `01-Extended DLLs/KxBase/conansi.c` 中实现 24-bit RGB 与 256 色到 Win32 控制台 16 色调色板的去白基线相对色度量化映射，离线测试 `test/ansi-features-test.exe` 全部通过（failures = 0），并生成新安装包 `D:\project\VxKex-NEXT\KexSetup_Release.exe`（SHA256: `5f7e816fd4cd74e8db1e84f8df1716e33a4787d574a63f88e340a6c8692dfefb`），待用户以管理员身份运行安装后实测验收。详见 [`docx/控制台SGR扩展颜色量化支持设计-20261101.md`](docx/控制台SGR扩展颜色量化支持设计-20261101.md) 与 `docx/当前工作.md`；
  9. **KxBase 补充 `QueryInterruptTimePrecise` 等实时时钟 API 导出以支持 Antigravity 1.4.12+ 正常升级（待部署验收）**：针对 Antigravity 1.10.0 后端 `agy.exe` (`1.4.12`，Go 1.24+) 启动报 `QueryInterruptTimePrecise not found` 崩溃问题，在 `01-Extended DLLs/KxBase/time.c` 与 `kxbase.def` 中实现并导出 `QueryInterruptTimePrecise`、`QueryInterruptTime` 及辅助计数器接口，实测 `agy.exe --version` (`1.4.12`) 与 `--help` 均退出码 0 正常执行，并将扩展脚本更新为自适应放开升级。最新全量安装包 `D:\project\VxKex-NEXT\KexSetup_Release.exe`（SHA256: `7fd868685c4ccfea346754815fac9f5a491039fc28493ccc7efbec8207ba49ac`）已包含第 8、9 两项修复。详见 [`docx/KxBase补充QueryInterruptTimePrecise导出支持Antigravity升级设计-20261101.md`](docx/KxBase补充QueryInterruptTimePrecise导出支持Antigravity升级设计-20261101.md)。
  10. **Bun 在 Windows 7 下 `ENOTSUP` 与网络失败修复完成（待部署验收）**：彻底排查查明 Bun / `uSockets` 在 `recv()` 中硬编码传入 Windows 8+ 标志位 `MSG_PUSH_IMMEDIATE (0x20)` 触发 `WSAEOPNOTSUPP (10045)` 导致出站连接报 `ENOTSUP` / 发送 `TCP RST`，以及入站服务报 `ENOTSUP: operation not supported on socket, read`，同时定位到 `WSOCK32.dll` 延迟加载绕过兼容层及 `SIO_TCP_INITIAL_RTO (0x98000011)` 控制码未处理问题。在 `KexDll/dllrewrt.c` 中将 `wsock32.dll` 纳入强制重写白名单，在 `01-Extended DLLs/KxNet/winsock.c` 与 `kxnet.def` 中实现并按序号导出 `recv @16`、`recvfrom @17`、`WSAIoctl @74`、`WSARecv @87`、`WSARecvFrom @89`，在 `kxnetp.h` 增加对应控制宏，并在 `forwards.c` 中消除重复导出冲突。全量安装包 `D:\project\VxKex-NEXT\KexSetup_Release.exe`（SHA256: `e173e24a9ecbef1f4bdd72d4ea1aaad37310bc173c9a6ef6ac1960d46b930dfa`）已构建完成，待部署验收。详见 [`docx/Bun在Win7下ENOTSUP与网络失败根因逆向分析-20261101.md`](docx/Bun在Win7下ENOTSUP与网络失败根因逆向分析-20261101.md) 与 [`docx/VxKex-NEXT修复Bun网络兼容性设计方案-20261101.md`](docx/VxKex-NEXT修复Bun网络兼容性设计方案-20261101.md)。
  11. **OpenCode `auth login` 登录界面框线乱码（`鈹?` / `鈼?` / `鈻?枲`）修复完成并验收通过（2026-11-13）**：根因为 Bun 启动时调用 `SetConsoleOutputCP(65001)` 后写 UTF-8 字节，而 PowerShell 936 守护把真实代码页改回 936，conhost 按 GBK 解码。在 `01-Extended DLLs/KxBase/console.c` 新增 `Ext_SetConsoleOutputCP` 记录应用声明的代码页，仅当“声明 65001 且真实代码页不是 65001”时把窄字符输出按 UTF-8 解码（跨调用残留拼接、8192 WCHAR 切片）后走宽字符管线，其他情况保持原生路径；`file.c` 的 `WriteFile` 转发条件同步覆盖；回滚开关 `VXKEX_NO_CONSOLE_UTF8=1`。离线测试 `test/ansi-features-test.exe` Test 8 全部通过（初始 936 控制台下 Test 2 第 324 行为既有双宽问题）。安装包 `KexSetup_Release.exe`（SHA256 `ED5C3F15493D181DC473554C8370968FCE6E824090886330EC5A2F5CD4DEEA9A`）已由用户部署，`opencode auth login` 框线与 `■` 显示正常，中文输入、斜杠菜单居中、问答菜单高亮均无回归。详见 [`docx/OpenCode登录界面乱码与UTF8字节流控制台输出修复方案-20261108.md`](docx/OpenCode登录界面乱码与UTF8字节流控制台输出修复方案-20261108.md)。
  12. **OpenCode 2.3.0 启动报 `error code 127` 修复完成并验收通过（2026-11-14）**：OpenCode 2.3.0 解压的 OpenTUI 渲染库（Zig 编译）静态导入 Win8+ 的 `ntdll!NtSetInformationVirtualMemory`（仅用于内存映射后的预取），`kxnt.dll` 缺该导出导致 `0xc0000139`。在 `KexDll/ntvmem.c` 实现（仅 `VmPrefetchInformation` 返回成功，另两类返回 `STATUS_NOT_SUPPORTED` 并记日志），由 `kxnt.def` 以 `Nt`/`Zw` 两名转发导出；删除 `NtDll.h` 中过时的 `NTSYSCALLAPI` 原型，改在 `KexDll.h` 声明。安装包 `KexSetup_Release.exe`（SHA256 `E89EC8B81D1853BC405DA517C429349DD0E0B1F3405BF7E490D767E925832E43`）已部署，`opencode` 2.3.0 正常启动，中文输入、斜杠菜单、问答高亮、`auth login` 框线、真实模型请求均通过。详见 [`docx/OpenCode-2.3.0升级后error-code-127原因分析与修复方案-20261113.md`](docx/OpenCode-2.3.0升级后error-code-127原因分析与修复方案-20261113.md)。
  13. **Codex 扩展升级后 "Codex could not start" 修复（2026-11-14 写入补丁，重载后日志显示界面已恢复）**：Codex 扩展 11-13 自动升级到 `26.1111.21308`，覆盖了 `out\extension.js`，10-24 打的界面启动等待 120 秒补丁丢失，回到官方写死的 30 秒；11-14 系统重启后首次冷启动 VS Code 时界面未在 30 秒内就绪，被替换为错误页。后端正常、非 API 缺失。已用版本无关的脚本 `docx/repair-codex-startup-timeout.cjs` 重新改为 120 秒。详见 [`docx/Codex升级后界面启动失败原因与修复-20261114.md`](docx/Codex升级后界面启动失败原因与修复-20261114.md)；
  14. **Codex 扩展 `26.1215.41732` 缺失 `mmdevapi.dll!ActivateAudioInterfaceAsync` 修复完成并验收通过（2026-12-20）**：新版 `codex.exe` 与 `codex-voice-host.exe` 静态导入 Win8+ 的 `mmdevapi.dll!ActivateAudioInterfaceAsync`（Rust `cpal-0.18.2`），导致 `0xc0000139` 启动崩溃。在 `KexDll/redirects.h` 新增 `mmdevapi -> kxmi`，在 `01-Extended DLLs/KxMi/mmdevapi.c` 基于 Win7 WASAPI（动态加载 `ole32.dll` + `IMMDeviceEnumerator` / `IMMDevice::Activate`）异步实现该函数（`VAD\Process_Loopback` 返回 `E_NOTIMPL`），并在 `forwards.c` / `kxmi.def` 保留 Win7 `mmdevapi.dll` 全部 18 个导出。Release x64/Win32 构建 0 错误 0 警告，静态导入清零，离线单元测试 113 项全通（Test 10 真实异步激活默认 `IAudioClient`）。安装包 `KexSetup_Release.exe`（同 `KexSetup_Release_1.2.3.2463_20261220_2131.exe`，SHA256 `7D6C9AF7B5919CCC1C7518E84D9EE07EA6C79D6B0D386CDF42AE19952F477716`）已部署并核对 4 个已安装 DLL 哈希一致；最新日志 `codex-00134422475926064477-316.vxl` 无硬错误，用户确认 Codex `26.1215.41732` 正常工作。详见 [`docx/Codex-26.1215升级后mmdevapi缺失ActivateAudioInterfaceAsync原因分析与修复方案-20261220.md`](docx/Codex-26.1215升级后mmdevapi缺失ActivateAudioInterfaceAsync原因分析与修复方案-20261220.md)。
  15. **Claude Code 2.1.353 工作区信任检查修复并验收通过（2026-12-20）**。后台因 `kxbase!GetAppContainerNamedObjectPath` 缺失退出 `0xC0000139`。已在 KxBase 补齐令牌查询和显式包 SID 路径转换。已部署 21:57 版，扩展自带程序的版本、帮助和信任检查均退出 0，用户确认插件正常。详见[原因与修复记录](docx/ClaudeCode-2.1.353工作区信任检查失败原因与修复-20261220.md)。
  16. **Win7 缺失的 13 个系统函数已全部实现、安装并验收（2026-12-24）**。遗留：PdfCraft 打印被它自己的文件检查拦住，要改 PdfCraft，等用户决定。新增 `KxPdf.dll`（PDFium）和 `KxCctl.dll`（TaskDialog）。测试用 `test\win7-missing-api-build.cmd`，须经 WMI 启动。完整构建会覆盖根目录的 `KexSetup_Release.exe`。安装包、验收步骤和限制见[会话交接](docx/13个缺失函数实现-会话交接-20261224.md)。
- **插件 / CLI 升级后起不来（`error code 127`、`0xc0000139`、`XXX not found`）**：先按 [`docx/VxKex下插件与CLI升级后API缺失排查手册-20261114.md`](docx/VxKex下插件与CLI升级后API缺失排查手册-20261114.md) 排查，工具为 `docx/vxkex-read-log.ps1`（读 VxKex 日志）与 `docx/vxkex-check-imports.ps1`（全量核对导入）。
- 相关排查设计与报告：[pwsh 字符双写黑屏与 VS Code 终端滚动重行排查解决](docx/pwsh黑屏与VSCode终端滚动重行排查解决-20261024.md)、`docx/当前工作.md`。
- 提交身份仅配置在本仓库：`liusj <liusj2000@users.noreply.github.com>`。

## 工作范围与会话恢复

- 本仓库根目录：`D:\project\VxKex-NEXT`。Cline/VxKex 的分析、设计、测试和交接资料统一保存在 `D:\project\VxKex-NEXT\docx`。
- 开始新会话先阅读 `D:\project\VxKex-NEXT\docx\当前工作.md`，再阅读其链接的排查文档。
- 用户说“继续上次工作”时从该固定入口恢复，不要求用户记住具体交接文件名。
- 恢复前核查 Git 状态、HEAD 和实际工具链；区分历史证据、未提交内容和本次实际测试，不仅凭旧文档宣称通过。
- 暂停或结束前更新恢复入口，记录完成状态、下一步、风险及未完成测试。
- 不修改、构建或提交 `D:\project\<external-project>` 的文件，不把本任务资料写入那个项目，也不影响其虚拟串口、驱动或验收工作。

## 从原项目 AGENTS.md 迁入的通用规则

- 先设计再编码，设计资料保存在本仓库 `docx` 下；修改前先阅读相关源码、工程文件和构建脚本。
- 遵守当前仓库的 C 代码、命名、ABI、导出及旧 SDK 约定，不套用原项目 Qt/CMake、分层架构、gtest 或驱动验收规则。
- 新增文件必须同步相关工程文件；测试使用本仓库已确认的方式，不凭空引入框架。
- 修改后回读核验文件，尽可能实际构建并测试；无法执行时明确记录阻断，不能把静态检查写成运行通过。
- Git 提交前检查差异，不覆盖用户改动、不使用破坏性清理、不提交无关文件。提交前缀可使用 `feat:`、`fix:`、`refactor:`、`docs:`。
- 所有文件定位和执行说明优先使用绝对路径。

## 构建工具链与编译方式

本机即目标环境：Windows 7 专业版 SP1 x64（6.1.7601）。工具链已按项目 CI（`.github/workflows/build.yml`）流程安装并实测可用，**不需要 Visual Studio**：工程的 `.vcxproj` 都是 `ToolsVersion="4.0"`，构建靠 MSBuild 4.0 + Microsoft.Cpp targets + VC10 编译器 + Windows SDK 7.1。

### 工具与安装路径

- 下载留存（均已校验哈希，未运行任何 SDK 安装器）：
  - 官方介质：`D:\tools\Win7SDK\GRMSDKX_EN_DVD.iso`（SHA1 `9203529F5F70D556A60C37F118A95214E6D10B5A`），解压媒体 `D:\tools\Win7SDK\media`。
  - 项目 CI 用包：`D:\tools\Win7SDK\Win7SDK-260730.zip`（SHA256 `8d90703130c4bc735fa215ee14cddf868e27c156b72065c434ec747d5f120d44`，与 build.yml 一致），解压目录 `D:\tools\Win7SDK\Win7SDK-260730`。
- 已安装的 C 盘关键路径：
  - SDK 环境脚本：`C:\Program Files\Microsoft SDKs\Windows\v7.1\Bin\SetEnv.cmd`
  - MSBuild C++ targets：`C:\Program Files (x86)\MSBuild\Microsoft.Cpp\v4.0\Microsoft.Cpp.Default.props`（可用 toolsets：`v90`、`v100`、`Windows7.1SDK`）
  - VC10 编译器：`C:\Program Files (x86)\Microsoft Visual Studio 10.0\VC\bin\cl.exe`、`...\VC\bin\amd64\cl.exe`、`...\VC\bin\x86_amd64\cl.exe`
  - GAC 工具：`C:\Program Files\Microsoft SDKs\Windows\v7.1\Bin\NETFX 4.0 Tools\x64\gacutil.exe`
  - MSBuild 引擎：`C:\Windows\Microsoft.NET\Framework64\v4.0.30319\MSBuild.exe`（4.0.30319.34209）
- 安装/回滚脚本（均在 `D:\tools\Win7SDK`）：`install-cdrive.ps1`（管理员；复制 + `reg import Registry\W7SDK.reg` + `gacutil /i` 4 个 CPPTasks）；`rollback-cdrive-install.ps1 -DryRun`（正式回滚需管理员）。备份与清单：`D:\tools\Win7SDK\cdrive-backup-20261013-225229\install-plan.json`。
- 旧路径说明：上一轮记录的 `prepare-win7-sdk.ps1`、`install-win7-sdk.ps1`（官方 setup 路线）仍在 `D:\tools\Win7SDK`，本轮未运行。
- Node在D:\project\claude-code-engineering\node-v22.22.2-win-x64 目录中
### 编译命令

必须显式加 `/p:TrackFileAccess=false`（原因见下），建议串行 `/m:1`：

```bat
call "C:\Program Files\Microsoft SDKs\Windows\v7.1\Bin\SetEnv.cmd" /x64
set VxKex_NEXT_Platform_Toolset=Windows7.1SDK
MSBuild.exe "D:\project\VxKex-NEXT\VxKex.sln" /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=Windows7.1SDK /p:TrackFileAccess=false /m:1
```

- 可直接复用的脚本：`D:\tools\Win7SDK\build-notrack-serial.cmd`（x64 Release）；改 `SetEnv.cmd /x86` 与 `/p:Platform=Win32` 即 Win32 构建。
- 项目自带 `01-Development Utilities\Build_Stable_Version_And_Clean.bat` 未传 `TrackFileAccess`，当前在本机会被 VxKex 打断；使用它之前需先处理该阻断或改造调用方式。
- 构建产物在 `D:\project\VxKex-NEXT\x64\Release\`、各工程 `x64\` 下，属生成物，不提交。

### 已知阻断：VxKex 与 MSBuild file tracker 冲突

- 本机安装的 VxKex NEXT 1.2.3.2463 会在 MSBuild 经 file tracker（Detours 注入）启动 `CL.exe` 时导入表重写失败：`STATUS_ACCESS_VIOLATION (0xc0000005)`，表现为模态框 "VxKex NEXT could not start because the DLL imports of the main process image could not be rewritten" 与 `MSB6006: "CL.exe" exited with code -536870909`。
- 观测：MSBuild 启动的 `CL.exe` 6/6 失败，手动启动的 9/9 成功；`cmd.exe`/`MSBuild.exe`/`CL.exe` 本身无 IFEO 配置，是被全局 `{VxKexPropagationVirtualKey}` 传播注入的。
- 绕开：`/p:TrackFileAccess=false`；并行 `/m` 仍会撞 `LNK1104: cannot open file 'KexDll.lib'` 的链接竞争，用 `/m:1` 或重跑。
- 细节与证据：`docx\编译工具下载落地-20261013.md`。修复 VxKex 该缺陷属独立任务，未开始。

## Shell、编码与工具约定

- 默认使用 PowerShell 7：`pwsh -NoProfile [-ExecutionPolicy Bypass] -File <脚本>`。本机本次终端显示 7.2.24；不沿用另一台环境的 7.6.6 或 VS2019 已安装声明。
- `.ps1` 尽量保持 Windows PowerShell 5.1 兜底兼容；含中文使用 UTF-8 with BOM，无 BOM 脚本保持纯 ASCII。
- 原生程序参数中的表达式先求值再双引号插值；复杂执行逻辑写入脚本，不用多层嵌套 `-Command`。
- 源文件编码、缩进与声明风格遵循本仓库现有文件，不批量转换既有文件。
- 历史 Python 路径：`D:\project\claude-code-engineering\python-3.11.9-embed-amd64`；需要使用时先确认存在和可运行。
- 终端工具多次报告无法观察完成或捕获 shell integration 输出；其 `Command exited with code 1` 不一定是子命令真实退出码。执行需记录真实退出码、输出到文件并回读验证。不能据此归因于 OpenAI API 故障。

## 项目与当前任务

- 用户 fork 的本地仓库在本目录；历史检查 HEAD：`f98d85759c0e5c40051d5a28339fee1a2bfb2e8d`。
- 解决目标：Win7 SP1 x64 上 Cline CLI 3.0.70 在当前 VxKex NEXT 1.2.3.2463 下的加载失败。
- 已确认首个阻断：Cline 静态导入 `ClosePseudoConsole`，当前安装的 `KxBase.dll` 缺少导出，已有 `--version` 失败日志报 `0xc0000139`。
- 相关源码位于 `D:\project\VxKex-NEXT\01-Extended DLLs\KxBase`，公共头文件在 `D:\project\VxKex-NEXT\00-Common Headers`。
- CI 文件为 `D:\project\VxKex-NEXT\.github\workflows\build.yml`，其中准备 Windows 7 SDK 并使用 `Windows7.1SDK` 工具链。不能假定只安装 .NET MSBuild 或 MinGW 即可构建。
- 工具链已按上述路径装好并实测编译通过；x64 Release 版 `KxBase.dll` 已产出（含 `ClosePseudoConsole` 等导出），但**未部署**，已安装的 `C:\Program Files\VxKex\Kex64\KxBase.dll` 仍是缺导出的旧版。

## 安全与验收边界

- 未经用户明确安排，不替换系统 DLL，不覆盖当前安装的 VxKex DLL，不修改 IFEO/版本伪装设置，不运行安装器或改变系统策略。
- 新产物使用独立输出目录，部署前准备备份、哈希核验和回滚方案；提权须由用户处理。
- 补齐导出不等于完整 ConPTY 实现；没有后端时不能返回成功或假句柄。
- 实现前核对官方接口契约和实际调用方行为；之后分阶段验证 ABI/导出、构建、`--version`、`--help`、交互及子进程功能。
- 现状：KxBase 伪控制台补丁源码已实施并编译通过（x64 Release），**未部署、未做 Cline 运行验证**；后续恢复须再次核实。

## Antigravity 插件后端重复下载缺陷与自动升级修复约定

- **核心背景与路径**：
  - VS Code 便携版路径：`D:\VSCode-win32-x64-1.107.1`
  - 扩展安装目录：`D:\VSCode-win32-x64-1.107.1\data\extensions\google.google-antigravity-X.Y.Z`
  - 后端二进制路径：`C:\Users\liusj\.gemini\bin\agy.exe`（大小约 200MB）
  - 安装日志路径：`C:\Users\liusj\.gemini\logs\install.log`
  - 历史诊断与修复文档：[`docx/Antigravity重复下载安装原因与修复-20261023.md`](docx/Antigravity重复下载安装原因与修复-20261023.md)、[`docx/Antigravity重复下载安装修复设计-20261023.md`](docx/Antigravity重复下载安装修复设计-20261023.md)
  - 备份与回滚工具：[`docx/repair-antigravity-backend-cache.ps1`](docx/repair-antigravity-backend-cache.ps1)

- **底层缺陷机制**：
  扩展在启动时调用 `inspectBinaryVersion` 执行 `execFile(agy.exe, ['--version'])`。在 Windows 7 兼容层环境下，该探测偶发失败或超出默认 5 秒超时限制。原版扩展在探测失败后，即使本地 `agy.exe` 文件完整无损且与官方清单哈希一致，也缺少对磁盘文件的 SHA512/SHA256 发布清单核验逻辑，而是直接盲目重新下载约 200MB 的后端，导致每次重启或重载窗口陷入“重复下载”死循环。

- **⚠️ 升级覆盖风险与 AI 助手自动修复触发规则（必须严格遵守）**：
  1. **升级覆盖风险**：当 Antigravity 扩展从 1.9.0 自动或手动升级到更高版本（如 1.9.1+）时，VS Code 会创建新的扩展子目录或全量覆盖 `extension.js`，导致之前应用的防重复下载补丁失效。
  2. **新会话自动检测机制**：
     - 当开启新会话、或用户提到/出现 `Installing Antigravity Backend: Downloading` 提示时，AI 助手**必须主动核查** `D:\VSCode-win32-x64-1.107.1\data\extensions\` 下最新启用的 Antigravity 扩展版本；
     - 读取该版本目录下的 `extension.js`，检查是否包含 `Reusing existing backend ... manifest verification` 标识；
  3. **自动分析与按记录修复流程**：
     - **若官方新版本已内置本地哈希比对复用机制**：保留官方实现，不注入历史补丁；
     - **若官方新版本仍未修复该缺陷**（即依然仅凭 `--version` 探测判定、无本地文件校验和直接重复触发下载）：
       AI 助手**必须自动根据本记录与设计文档**执行修复流程：
       - ① 备份新版 `extension.js` 为 `extension.js.original` 并记录 SHA256 到备份目录（如 `data\antigravity-repair-backups\`）；
       - ② 在新版 `extension.js` 中定位 `acquireInstalledBinaryPath` 与 `inspectBinaryVersion` 函数；
       - ③ 植入安全校验逻辑：在版本探测失败时，调用 Node 内置 `crypto` 计算现有 `agy.exe` 的 SHA512/SHA256 并与当前已拉取的发布清单比对，若完全一致则将清单版本写入缓存并返回“版本有效，跳过下载”；
       - ④ 执行 `node --check` 语法与健全性验证；
       - ⑤ 验证通过后写入补丁，并指引用户执行 `Developer: Reload Window` 重载生效。

## Codex 插件界面启动等待补丁与升级后复查约定

- **背景**：Codex 扩展（`openai.chatgpt`）的侧栏界面有一个写死 30 秒的启动监视器，到期就把界面替换成 "Codex could not start" 静态错误页。本机冷启动时界面常常超过 30 秒才就绪，所以把它改成了 120 秒。**扩展每次升级都会覆盖 `out\extension.js`，补丁随之丢失**，而且要到下一次冷启动（例如系统重启后首次打开 VS Code）才暴露。
- **新会话自动检查**：开启新会话，或用户提到 / 出现 "Codex could not start" 时，AI 助手必须主动运行：
  `D:\project\claude-code-engineering\node-v22.22.2-win-x64\node.exe D:\project\VxKex-NEXT\docx\repair-codex-startup-timeout.cjs --check`
  - 退出码 0：已是 120 秒，无需处理；
  - 退出码 2：官方 30 秒原版，运行同一脚本的 `--apply`（自动备份、语法校验、核对哈希），然后提示用户执行 `Developer: Reload Window`；
  - 退出码 3：监视器代码与已知形态不符，**不得硬改**，先阅读新版 `out\extension.js` 中 `renderer_ready_timeout` 附近的实现，确认官方是否已调整，再决定。
- **判断是否属于此问题**：看最新会话的 `Codex.log` 是否有 `renderer_ready_timeout` 及其 `timeoutMs`；同时有 `Initialize received` 说明后端正常。若 `timeoutMs` 已是 120000 仍超时，不再加长，按文档第五节收集日志另行分析。
- **边界**：AI 助手不能自行重载窗口（会中断当前会话）；是否关闭该扩展的自动更新由用户决定。
- 文档：[`docx/Codex升级后界面启动失败原因与修复-20261114.md`](docx/Codex升级后界面启动失败原因与修复-20261114.md)；备份目录：`D:\VSCode-win32-x64-1.107.1\data\codex-startup-timeout-backups\`。