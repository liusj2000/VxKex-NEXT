本版让 **WebView2 159** 可以在 **Windows 7 SP1 x64** 上运行，为 PowerShell 7 补上了缺少的系统组件，并修复了几个会影响多种新程序的问题。使用 WebView2 显示界面的程序，以及在 PowerShell 7 中使用 `Get-Acl` 的用户，建议升级。

本版包含 12 月 24 日版的全部内容。

## 新增支持

### WebView2 159

补上了 WebView2 159.0.4402.78 用到、而 12 月 24 日版缺少的 18 个函数，并解决了它启动后立即退出的问题。已用 BetterSPICE 实际运行：界面显示、仿真、打开和保存文件都正常。

| 所在系统文件 | 函数 |
| --- | --- |
| `kernel32.dll` 及相关组件 | `GetCurrentPackagePath`、`GetPackageApplicationIds`、`OpenPackageInfoByFullName`、`RegisterAppStateChangeNotification`、`UnregisterAppStateChangeNotification` |
| `user32.dll` | `GetPointerDevice`、`GetPointerInputTransform` |
| `powrprof.dll` | `PowerRegisterForEffectivePowerModeNotifications`、`PowerUnregisterFromEffectivePowerModeNotifications` |
| `wininet.dll` | `InternetGetCookieEx2`、`InternetFreeCookies` |
| `netapi32.dll` | `NetGetAadJoinInformation`、`NetFreeAadJoinInformation` |
| `tbs.dll` | `Tbsi_GetDeviceInfo`、`Tbsi_Get_TCG_Log_Ex` |
| `ncrypt.dll` | `NCryptCreateClaim` |
| `mfsensorgroup.dll` | `MFCreateSensorGroup` |
| `dcomp.dll` | `DCompositionCreateSurfaceHandle` |

### PowerShell 7

`Get-Acl` 和 `Set-Acl` 不再提示找不到 `api-ms-win-core-processsecurity-l1-1-0.dll`。同时补上了 PowerShell 7 用到的另外 9 个系统组件名称。

### 其他函数

| 函数 | 说明 |
| --- | --- |
| `FlsGetValue2`、`TlsGetValue2` | 读取线程数据，不改变最后的错误代码 |
| `IsUserCetAvailableInEnvironment` | 如实返回“不支持”，Windows 7 没有这项硬件保护功能 |
| `MFTEnum2` | 列出音视频编解码器 |
| `PowerRegisterSuspendResumeNotification` | 原来总是失败，现在能收到休眠和唤醒通知 |

## 修复

- `GetCurrentProcessToken` 等固定令牌句柄现在可以正常查询。原来会返回错误 6（句柄无效）。
- 高分辨率缩放和触控相关的函数，不再误调用主程序中同名的函数。
- `RegisterSuspendResumeNotification` 现在返回正确的句柄。原来返回的值不能用来取消通知。
- 修复 `GetStagedPackagePathByFullName` 只查询长度时的崩溃。

## 验证与限制

- x64 和 Win32 构建均为 0 错误、0 警告。两种架构各有 889 项测试通过、0 项失败、6 项跳过。
- 安装后已实测 BetterSPICE（WebView2 159）和 [Open Skydive 0.6.5](https://github.com/liusj2000/open-skydive/releases/tag/win7-0.6.5-20261227)，均能正常使用。
- 休眠和唤醒通知只用模拟的系统消息测过，没有让电脑真正休眠。
- 以下函数依赖 Windows 7 没有的系统组件，只会如实返回“没有”或“不支持”：`GetCurrentPackagePath`、`GetPackageApplicationIds`、`OpenPackageInfoByFullName`、`NCryptCreateClaim`、`MFCreateSensorGroup`、`DCompositionCreateSurfaceHandle`。
- 测试电脑没有触摸屏、手写笔和 TPM 芯片，相关函数只测过“没有该设备”的情况。
- `MFTEnum2` 指定显卡时，不会列出硬件编解码器。

## Windows 补丁（按需下载）

一直正常更新的 Windows 7 通常已经装有这些补丁。在命令提示符中运行 `wmic qfe get HotFixID` 可以查看已安装的补丁，只需下载缺少的。以下文件只适用于 64 位 Windows 7 SP1，请在安装 VxKex 之前安装，并按提示重启。

| 补丁 | 用途 | 是否需要 | 下载 |
| --- | --- | --- | --- |
| KB4490628 | 更新 Windows 的补丁安装组件，请先于 KB4474419 安装 | 建议安装 | [9.1 MB](https://github.com/liusj2000/VxKex-NEXT/releases/download/KexSetup_Release_1.2.3.2463_20261114_1313/Windows6.1-KB4490628-x64.msu) |
| KB4474419 | 识别 SHA-2 数字签名，许多新程序和驱动需要 | 建议安装 | [53.3 MB](https://github.com/liusj2000/VxKex-NEXT/releases/download/KexSetup_Release_1.2.3.2463_20261114_1313/Windows6.1-KB4474419-v3-x64.msu) |
| KB3063858 | 安全的 DLL 搜索方式，已包含 KB2533623 的功能 | 许多程序需要，安装 VxKex 时会检查 | [1.7 MB](https://github.com/liusj2000/VxKex-NEXT/releases/download/KexSetup_Release_1.2.3.2463_20261114_1313/Windows6.1-KB3063858-x64.msu) |
| KB2670838 | 平台更新，提供 Direct3D 11.1 等图形组件 | 许多程序需要，安装 VxKex 时会检查；显示和打印 PDF 也要用到 | [11.3 MB](https://github.com/liusj2000/VxKex-NEXT/releases/download/KexSetup_Release_1.2.3.2463_20261114_1313/Windows6.1-KB2670838-x64.msu) |
| KB2999226 | 通用 C 运行库（UCRT） | 许多程序需要；已装有 Visual C++ 2015-2022 运行库时不必再装 | [1.0 MB](https://github.com/liusj2000/VxKex-NEXT/releases/download/KexSetup_Release_1.2.3.2463_20261114_1313/Windows6.1-KB2999226-x64.win7.msu) |
| KB3191566 | Windows PowerShell 5.1，需要先安装 .NET Framework 4.5.2 或更高版本 | 可选，VxKex 本身不需要 | [64.9 MB](https://github.com/liusj2000/VxKex-NEXT/releases/download/KexSetup_Release_1.2.3.2463_20261114_1313/Win7AndW2K8R2-KB3191566-x64.msu) |

这些文件存放在 [11 月 14 日版的发布页](https://github.com/liusj2000/VxKex-NEXT/releases/tag/KexSetup_Release_1.2.3.2463_20261114_1313)，也可以在那里一起下载。

## 下载与安装

从本页 **Assets** 下载 `KexSetup_Release_1.2.3.2463_20261227_2020.exe`，保存工作并退出 VS Code 等正在使用 VxKex 的程序，以管理员身份运行安装包，完成后重启电脑。可以直接覆盖安装。

| 项目 | 内容 |
| --- | --- |
| 构建版本 | `1.2.3.2463_20261227_2020` |
| 文件大小 | 10,319,823 字节 |
| SHA256 | `FA93BBE1F736AC98A914EDD21C813B71D392D3983F431E9C0E7ED0D68D7524F2` |

构建版本末尾的 `20261227_2020` 是编译日期和时间（12 月 27 日 20:20）。

PDFium 及其组件的许可证在安装目录的 `PDFium Licenses.txt` 和 `PDFium Rust Licenses.html` 中。

[查看自 12 月 24 日版以来的全部改动](https://github.com/liusj2000/VxKex-NEXT/compare/9f868632b1c2a1d28a252caf183f02d753fa2478...2a95e05a8cab2807f6f880f95932419009baa191)
