# Claude Code 2.1.353 无法检查文件夹信任状态

**已部署并通过用户实机验收。** 2026-12-20，Windows 7 SP1 x64，便携版 VS Code 1.107.1，VxKex NEXT 1.2.3.2463。工作区为 `D:\project\VxKex-NEXT`。

## 现象与证据

侧栏显示 “Claude Code couldn’t check whether this folder is trusted” 和退出码 `3221225785`。这是 `0xC0000139`（STATUS_ENTRYPOINT_NOT_FOUND）。扩展未拿到检查结果，不能据此判断文件夹是否受信任。

- `D:\VSCode-win32-x64-1.107.1\data\user-data\logs\20261220T213941\window1\exthost\Anthropic.claude-code\Claude VSCode.log` 在 21:46:15 记录 `workspace-trust gave no report`，同时出现认证状态 JSON 为空和配置缓存加载失败。
- 本机 `extension.js` 调用内置程序执行 `--setting-sources user workspace-trust --json --trust-only`，根据返回的 JSON 判断信任状态。日志中使用的是扩展内的 `resources\native-binary\claude.exe`，与 PATH 中的独立 CLI 分开。
- 同一秒前后的 `%LOCALAPPDATA%\VxKex\Logs\claude-00134422479766667082-5688.vxl` 和 `claude-00134422479766088619-3240.vxl` 均记录硬错误，缺少 `kxbase!GetAppContainerNamedObjectPath`。主程序在进入命令处理前就加载失败。
- 修复前核对扩展二进制（SHA256 `133E0A0BCD1DA2CE0184474E050D8976E76B8697E499B46B537ADB4AF905C9DB`）的 585 项导入。旧版 Kex64 唯一缺失的静态导入是 `kernel32.dll` 重定向到 `kxbase` 后的上述函数，延迟导入缺失和未核实转发均为 0。

## 设计与边界

按 [Microsoft Learn 接口说明](https://learn.microsoft.com/zh-cn/windows/win32/api/securityappcontainer/nf-securityappcontainer-getappcontainernamedobjectpath)，该函数从 Windows 8 起提供，查询 AppContainer 的命名对象路径，失败返回 FALSE 并通过 GetLastError 报错。

在 `00-Common Headers/KxBase.h` 声明五参数 BOOL WINAPI 接口，在 `01-Extended DLLs/KxBase/security.c` 实现并在同目录 `kxbase.def` 按名导出。缺少必需的长度指针时返回 FALSE 和 ERROR_INVALID_PARAMETER。保留原有工作区信任、权限、登录和沙箱配置。

验证覆盖 x64 与 Win32 导出、静态导入复核、离线失败语义和扩展实际使用的只读检查。安装由用户操作，保留上一版安装包以备回滚。

## 深入核查后的实现方案

首版只补齐加载入口，所有有效调用都返回不支持。复查调用点后将实现细分如下，以下方案取代首版。

1. `claude.exe` x64 在首选映像地址 `0x144435C3B` 通过导入槽 `0x14A196D88` 调用，Token 和 AppContainerSid 均为 NULL，初始容量 256 个 WCHAR，返回长度初值 0。调用方检查返回长度，长度不足时还读取 LastError。普通 Win7 进程没有 AppContainer SID，不能返回虚构的共享目录。
2. 有令牌时查询 TokenAppContainerSid，既没有令牌也没有 SID 时先取线程令牌，无模拟令牌才取进程令牌。Win7 不支持这一信息类时，另查 TokenType 核验句柄和权限。普通令牌返回 [ERROR_NOT_APPCONTAINER（4250）](https://learn.microsoft.com/zh-cn/windows/win32/debug/system-error-codes--4000-5999-) 和长度 0。该错误码为兼容选择，未与新版 Windows 的全部错误分支逐项对照。参见 [TokenAppContainerSid 契约](https://learn.microsoft.com/en-us/windows/win32/api/winnt/ne-winnt-token_information_class)。
3. 显式传入包 SID 时校验结构、包颁发机构、首个 RID 和父包或子包长度。通过 ntdll 的 RtlConvertSidToUnicodeString 生成相对路径 `AppContainerNamedObjects\<SID>`。长度以 WCHAR 为单位，含终止 NUL，查询长度或缓冲区过短时给出所需大小和 ERROR_INSUFFICIENT_BUFFER，不写部分结果。令牌和 SID 同时提供时拒绝混用。路径格式和互斥行为参考[公开的 Windows 调用观察](https://stackoverflow.com/questions/63948391/anyone-has-experience-on-using-getappcontainernamedobjectpath)，并参照[微软命名对象共享说明](https://learn.microsoft.com/en-us/windows/apps/develop/communication/sharing-named-objects)。
4. 路径查询不创建对象目录，也不授予访问权。Win7 的[私有命名空间](https://learn.microsoft.com/en-us/windows/win32/sync/object-namespaces)需要参与进程显式创建或打开边界，不能透明替代内核 AppContainer。项目 `KxMi/userenv.c` 中创建配置和从名称派生 SID 的接口仍返回 E_NOTIMPL。本次不模拟容器安全边界。

## 构建与验证记录

本轮从 `c48732410931b2e1e1c5bc7faf0ac4c0fb5eee55` 开始，初始工作树干净。PowerShell 7.6.7，SDK 7.1、VC10、MSBuild 4.0。本次使用 WMI 启动独立构建进程，设置 `_CL_=/MP1`、`/m:1`、`/p:TrackFileAccess=false` 和 `/p:PlatformToolset=Windows7.1SDK`。实现复用工程中已有的 security.c 并在 `00-Common Headers/NtDll.h` 补充 ntdll 函数声明。回归测试放在 `test/ansi-features-test.c` 的 Test 11。

| 检查项 | 2026-12-20 最终结果 |
| --- | --- |
| 旧版复现 | Node 运行原版扩展程序 `--version` 返回 3221225785，`claude-00134422482812900970-6132.vxl` 仍指向已安装的旧 KxBase |
| Release 构建 | x64、Win32 均 0 警告、0 错误 |
| 包内 DLL | 两个架构的 KxBase 与构建文件 SHA256 逐一相同。dumpbin 均显示按名导出，Win32 内部符号为 `_GetAppContainerNamedObjectPath@20` |
| 原版扩展导入复核 | 对 x64 构建目录检查 585 项。静态、延迟缺失及未核实转发均为 0，退出码 0 |
| x64 离线实测 | `test\x64\Release\ansi-features-test.exe` 在 CP437 下两次运行均 134 PASS、0 FAIL，退出码 0。Test 11 覆盖当前身份、显式令牌、无效句柄、参数冲突、父子包路径、长度、越界哨兵和无效 SID。Win32 仅核对构建与导出 |
| 安装包校验 | 7zr 完整性测试退出码 0，60 个文件。最终日志位于 `.tools\claude-21353\v2\`，包括 x64.log、Win32.log、rerun.log、rerun.exit 和 exports32/64.txt |
| 部署核对 | 已安装的 Kex64、Kex32 两份 KxBase.dll 与下表最终构建哈希一致。对已安装目录复核 585 项导入，缺失和未核实转发均为 0 |
| 原版程序实测 | `--version` 输出 `2.1.353 (Claude Code)`，`--help` 正常，`--setting-sources user workspace-trust --json --trust-only` 返回 `{"trusted":true}`（仅摘录信任字段）。三条命令均退出 0 |
| VS Code 验收 | 用户确认插件问题解决。22:03:56 的 `claude-00134422489547845919-4012.vxl` 和 22:05:32 的 `claude-00134422491324380795-4368.vxl` 均无加载硬错误 |

**安装前的隔离试验仅供排查参考。** 为尝试安装前验证，曾对隔离副本尝试 .local 加载，仍返回 0xC0000139，未得到能确认使用新 DLL 的进程日志。在临时副本上按项目规则预映射静态与延迟导入后，通过 WMI 单独运行 `--version` 退出 3，未输出版本。此环境没有复现 VS Code 的完整加载过程，退出 3 的原因尚未确定。未继续执行该副本的帮助、信任检查或对话。临时二进制已清理，原扩展程序哈希复核未变。 部署后原版程序实测没有复现退出码 3。

## 安装、验收与回滚

使用 `D:\project\VxKex-NEXT\KexSetup_Release.exe`（5,041,227 字节），与 `KexSetup_Release_1.2.3.2463_20261220_2157.exe` 内容相同。仅使用这个最终版本。若安装前需回退准备，请保留同目录 21:31 版安装包。

| 文件 | SHA256 |
| --- | --- |
| 最终安装包 | `6D46073BC9BA08CE8C14ABF5378DBDDDA8AA1D771912A47F9272EC094437B3C2` |
| Kex64\KxBase.dll | `96B53E307CC0AFB1049F5270B8F3EA5E494C9491300E55E6D719D07ADF93378B` |
| Kex32\KxBase.dll | `B198234A221F0C896E94587AFFC6F791FBEF17D496D2ECCA0C56C58F98E2B587` |
| 上一版 `KexSetup_Release_1.2.3.2463_20261220_2131.exe` | `7D6C9AF7B5919CCC1C7518E84D9EE07EA6C79D6B0D386CDF42AE19952F477716` |

1. 保存工作并退出 VS Code，用管理员身份运行最终安装包，按安装提示重启。若有回归，退出相关程序，用同样方式重新安装 21:31 版并复核哈希。不要单独覆盖正在使用的 DLL。
2. 重新打开该工作区，在沿用 VxKex 的 VS Code 终端执行下列 PowerShell 命令。若扩展已升级，先按最新日志更正路径。

```powershell
Set-Location 'D:\project\VxKex-NEXT'
Get-FileHash 'C:\Program Files\VxKex\Kex64\KxBase.dll','C:\Program Files\VxKex\Kex32\KxBase.dll'
$exe = 'D:\VSCode-win32-x64-1.107.1\data\extensions\anthropic.claude-code-2.1.353-win32-x64\resources\native-binary\claude.exe'
& .\docx\vxkex-check-imports.ps1 -Target $exe
& $exe --version
& $exe --help
& $exe --setting-sources user workspace-trust --json --trust-only
$LASTEXITCODE
& .\docx\vxkex-read-log.ps1 -Name claude -Last 3
```

3. 预期导入缺失为 0，版本和帮助正常，检查返回包含布尔字段 `trusted` 的 JSON，最新对应日志无入口点硬错误。返回 false 表示检查已给出结果，是否信任按实际项目由用户决定。再到侧栏点击 Try again，确认提示消失且会话可启动。真实模型请求、子进程及容器相关操作尚未验证。若仍失败，按新进程 PID 和时间对照 Claude VSCode.log 与 .vxl，先核实加载的 KxBase 路径、哈希和新退出码。
