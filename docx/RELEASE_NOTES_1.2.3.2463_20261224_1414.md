本版为 **Windows 7 SP1 x64** 补上了 13 个系统函数。有些新程序启动时提示“无法定位程序输入点”或报错 `0xC0000139`，如果缺少的正是下面列出的函数，升级后即可解决。使用 Windows 系统 PDF 组件的程序，现在也能在 Windows 7 上显示和打印 PDF。

本版包含 12 月 20 日版的全部修复（Codex 和 Claude Code 扩展无法启动的问题）。

## 新增的函数

| 所在系统文件 | 函数 | 用途 |
| --- | --- | --- |
| `kernel32.dll` | `GetDiskSpaceInformationW`、`IsNativeVhdBoot`、`CheckTokenCapability` | 查询磁盘空间、启动方式和权限 |
| `user32.dll` | `SetThreadDpiHostingBehavior`、`GetThreadDpiHostingBehavior`、`GetWindowDpiHostingBehavior`、`SetDialogDpiChangeBehavior`、`GetDialogDpiChangeBehavior`、`InheritWindowMonitor` | 高分辨率屏幕的缩放设置和多显示器 |
| `shcore.dll` | `CreateRandomAccessStreamOnFile` | 以 Windows 运行时的方式读写文件 |
| `windows.data.pdf.dll` | `PdfCreateRenderer` | 显示和打印 PDF |
| `comctl32.dll` | `TaskDialog`、`TaskDialogIndirect` | 新式对话框，供没有声明使用第 6 版公共控件的程序调用 |

这些函数都有实际功能，不是只让程序能启动的空函数。PDF 功能还包括 `Windows.Data.Pdf` 的打开、读取和渲染接口。

**为什么附带 PDFium**：Windows 7 没有能解析和绘制 PDF 的系统组件，所以本版附带了 Google 的开源 PDF 引擎 PDFium（Chrome 也用它显示 PDF），由它完成实际绘制。安装包因此比上一版大了约 5 MB。附带的是第三方项目 [pdfium-binaries](https://github.com/bblanchon/pdfium-binaries/releases/tag/chromium%2F8230) 编译好的 162.0.8230.0 版，改名为 `kexpdfium.dll`，以免与其他软件自带的 `pdfium.dll` 混用。本仓库不含 PDFium 源码，源码见 [PDFium 官方仓库](https://pdfium.googlesource.com/pdfium/)的 `chromium/8230` 分支。

## 没有 3D 加速的电脑

系统 PDF 组件的打印需要 Direct3D 11。虚拟机或显卡驱动不支持时，程序会报错 `0x887A0004`。本版新增了改用 CPU 绘制的选项，默认关闭，因为它会让部分程序变慢。需要时，先设置环境变量再从同一个命令提示符窗口启动程序：

```bat
set VXKEX_D3D11_WARP_FALLBACK=1
```

## 验证与限制

- x64 和 Win32 构建均为 0 错误、0 警告。两种架构各有 446 项测试通过、0 项失败、2 项跳过。跳过的是从虚拟磁盘启动的电脑和 `subst` 虚拟盘符。
- 安装后已实测：两种架构的程序都能调用全部 13 个函数。VS Code、Codex、Claude Code 和 OpenCode 都能正常启动。
- PDF 打印只用 Microsoft XPS Document Writer 虚拟打印机测过，没有测试真实打印机。
- 没有与 Windows 10 逐项对照，个别错误码和细节可能不同。
- PDF 页面的首选缩放比例固定返回 1.0。高对比度设置只保存，不影响绘制结果。
- 有些程序会先检查 `System32` 里有没有 `windows.data.pdf.dll` 文件，找不到就关闭打印功能。VxKex 不会在 `System32` 里放这个文件，这类程序需要自行调整。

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

从本页 **Assets** 下载 `KexSetup_Release_1.2.3.2463_20261224_1414.exe`，保存工作并退出 VS Code 等正在使用 VxKex 的程序，以管理员身份运行安装包，完成后重启电脑。

| 项目 | 内容 |
| --- | --- |
| 构建版本 | `1.2.3.2463_20261224_1414` |
| 文件大小 | 10,298,745 字节 |
| SHA256 | `EDEA6DD02786801A2901BEC180EA39F6165EDDF2439E99E6F0B4BD38754D2879` |

PDFium 及其组件的许可证在安装目录的 `PDFium Licenses.txt` 和 `PDFium Rust Licenses.html` 中。

[查看自 12 月 20 日版以来的全部改动](https://github.com/liusj2000/VxKex-NEXT/compare/789c7ef4d9d66f78c4bdc750d6aa610f68d7627f...9f868632b1c2a1d28a252caf183f02d753fa2478)
