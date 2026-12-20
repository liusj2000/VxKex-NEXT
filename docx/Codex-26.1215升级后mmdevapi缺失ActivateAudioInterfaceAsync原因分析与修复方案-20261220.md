# Codex 扩展 `26.1215.41732` 升级后 `mmdevapi.dll!ActivateAudioInterfaceAsync` 缺失原因分析与修复方案

**日期**：2026-12-20  
**环境**：Windows 7 SP1 x64（Build 6.1.7601）+ VxKex NEXT  
**目标版本**：`openai.chatgpt-26.1215.41732-win32-x64`（不回退版本）  
**状态**：已部署并实机验收通过（2026-12-20）。Release x64 与 Release Win32 全量构建通过（0 错误 0 警告），静态导入核对清零，离线单元测试 113 项全部通过（failures = 0）；用户已安装新安装包并在 VS Code 中确认 Codex `26.1215.41732-win32-x64` 恢复正常工作。

---

## 一、故障现象

2026-12-20 20:37，VS Code 便携版中的 Codex 扩展自动从 `26.1120.50957-win32-x64` 升级到 `26.1215.41732-win32-x64`（同批安装了 `openai.codex-audio-26.1215.41732`）。此后 Codex 界面显示 `"ChatGPT hit a snag / Check your connection"`，并非网络或代理问题。

1. **后端进程启动即崩溃**（[Codex.log](file:///D:/VSCode-win32-x64-1.107.1/data/user-data/logs/20261220T164102/window1/exthost/openai.chatgpt/Codex.log)）：
   ```text
   Codex app-server process exited unexpectedly (code=3221225785 (0xc0000139), signal=null)
   ```
   本地 `codex app-server` 未启动，前端 `account/read` 和 `config/read` 全部报 `Codex app-server is not available`，UI 兜底提示连接错误。
2. **VxKex 日志定位缺失入口点**（`codex-00134422439337847480-5512.vxl` 及复现日志 `codex-00134422455658893601-6124.vxl`）：
   ```text
   [1] Hard errors:
         1 x  STATUS_ENTRYPOINT_NOT_FOUND (0xc0000139)   parameter1="ActivateAudioInterfaceAsync"   parameter2="mmdevapi.dll"
   ```
3. **启动等待补丁状态核查**：
   运行 `repair-codex-startup-timeout.cjs --check` 退出码 0，确认 `26.1215.41732-win32-x64` 的 `out\extension.js`（SHA256 `73B7CCB0B71B5FF7EB7BA2D0C3F1940A39E3918EA52C31631CA213D1093DD91D`）已是 120 秒等待补丁，排除启动超时原因。

---

## 二、全量导入扫描与调用点分析

### 1. 全量二进制静态导入核对

使用 [`vxkex-check-imports.ps1`](vxkex-check-imports.ps1) 对 `openai.chatgpt-26.1215.41732-win32-x64` 与 `openai.codex-audio-26.1215.41732` 下全部 Windows PE 二进制（含 `codex.exe`、`codex-voice-host.exe`、`codex-code-mode-host.exe`、`codex-command-runner.exe`、`codex-windows-sandbox-setup.exe`、`rg.exe`、GStreamer/GLib 全家桶 DLL、`pv_recorder.node`）进行扫描：

| 二进制 | 静态导入总数 | 缺失项 |
| --- | --- | --- |
| `bin\windows-x86_64\codex.exe` | 507 | 仅 `mmdevapi.dll!ActivateAudioInterfaceAsync`（1 项） |
| `bin\windows-x86_64\codex-resources\voice\bin\codex-voice-host.exe` | 288 | 仅 `mmdevapi.dll!ActivateAudioInterfaceAsync`（1 项） |
| 其余所有 Windows `.exe` / `.dll` / `.node` | — | **0 缺失** |

注：`openai.codex-audio-26.1215.41732\vendor\pvrecorder\lib\` 下的 `linux/`、`mac/` 目录为非 PE 文件（脚本报 `Not an MZ file`，属正常）。

### 2. 调用点与接口核查

- `codex.exe`（IAT RVA `0x13fb2fc0`，调用点 RVA `0x10b7e7d2`）与 `codex-voice-host.exe`（IAT RVA `0x7bf200`，调用点 RVA `0x137c66`）均来自 Rust `cpal-0.18.2` 的 `wasapi` 后端；
- 调用参数均请求 `IID_IAudioClient`（`1cb9ad4c-dbfa-4c32-b178-c2f568a703b2`），`activationParams = NULL`；
- 二进制中同时包含 `CLSID_MMDeviceEnumerator`、`IID_IMMDeviceEnumerator`、`DEVINTERFACE_AUDIO_RENDER`（`{E6327CAD-DCEC-4949-AE8A-991E976A79D2}`）和 `DEVINTERFACE_AUDIO_CAPTURE`（`{2EEF81BE-33FA-4800-9670-1CD474972C3F}`）。

### 3. Windows 7 系统 `mmdevapi.dll` 现状

`dumpbin /EXPORTS` 核对 `C:\Windows\System32\mmdevapi.dll` 与 `C:\Windows\SysWOW64\mmdevapi.dll`，两者导出完全一致，共 18 个导出：
- `@2..@15`：14 个 `[NONAME]` 序号导出；
- `@16..@19`：4 个 COM 入口（`DllCanUnloadNow`、`DllGetClassObject`、`DllRegisterServer`、`DllUnregisterServer`）。

`ActivateAudioInterfaceAsync` 是 Windows 8 新增 API，Win7 系统 `mmdevapi.dll` 无此导出，且此前 `KexDll\redirects.h` 未对 `mmdevapi` 做重定向。

---

## 三、架构与修复方案

### 1. 路由设计：`mmdevapi` → `kxmi`

- 不新增独立 DLL，直接复用现有 `KxMi.dll`（`"kxmi"` 长度 4 ≤ `"mmdevapi"` 长度 8，满足导入表原地重写约束）；
- 在 [`KexDll\redirects.h`](../KexDll/redirects.h) 中增加 `DLL_REDIRECT("mmdevapi", "kxmi")`。

### 2. 完整保留 Win7 原生 `mmdevapi.dll` 导出

- 在 [`01-Extended DLLs\KxMi\forwards.c`](../01-Extended%20DLLs/KxMi/forwards.c) 中保留全部 18 个转发：
  - `@2..@15`：`#pragma comment(linker, "/EXPORT:__OrdinalFunctionN=mmdevapi.#N,@N,NONAME")`，与 `userenv` 的 `@104..@219` 无序号冲突；
  - 4 个 COM 入口：`#pragma comment(linker, "/EXPORT:Dll...=mmdevapi.Dll...,PRIVATE")`。
- **构建踩坑记录**：
  1. 在 `kxmi.def` 中对 `DllCanUnloadNow` 等 4 个符号指定显式序号 `@16..@19` 会触发 VC10 链接警告 `LNK4222`（工程开启 `/WX` 视为错误）；
  2. 移除序号后在 `kxmi.def` 写 `DllCanUnloadNow = mmdevapi.DllCanUnloadNow PRIVATE` 又触发 `LNK2001`（VC10 `.def` 解析器不兼容该写法）；
  3. 最终将 4 个 COM 转发移至 `forwards.c` 的 `#pragma comment(linker, "/EXPORT:...=mmdevapi....,PRIVATE")` 后，x64 与 Win32 均 0 警告 0 错误通过。

### 3. `ActivateAudioInterfaceAsync` 基于 Win7 WASAPI 的真实异步实现

新增 [`01-Extended DLLs\KxMi\mmdevapi.c`](../01-Extended%20DLLs/KxMi/mmdevapi.c)（避免引入与 `buildcfg.h` `NOGDI` 冲突的 `<mmdeviceapi.h>` / `<ole2.h>`，直接按 Windows SDK 二进制 ABI 定义最小 C COM 虚表与 `KXMI_PROPVARIANT_STORAGE`）：

1. **参数校验与边界**：
   - `ActivationOperation == NULL` → `E_POINTER`；
   - `DeviceInterfacePath == NULL || RefIID == NULL || CompletionHandler == NULL` → `E_INVALIDARG`；
   - `VAD\Process_Loopback`（Win10+ 进程回环采集）→ 记录警告日志并返回 `E_NOTIMPL`，不伪造成功。
2. **动态加载系统 `ole32.dll`**：
   - 按 `tbs.c` 惯例在 `LoadLibraryW` 期间临时关闭 `Teb->KexLdrShouldRewriteDll`；
   - 解析并缓存 `CoInitializeEx`、`CoUninitialize`、`CoCreateInstance`、`PropVariantCopy`、`PropVariantClear`。
3. **异步操作 COM 对象（`IActivateAudioInterfaceAsyncOperation`）**：
   - `QueryInterface` 支持 `IID_IUnknown`、`IID_IActivateAudioInterfaceAsyncOperation`、`IID_IAgileObject`；
   - `GetActivateResult` 在完成前返回 `E_ILLEGAL_METHOD_CALL (0x8000000E)`，完成后按引用计数约定返回激活结果和接口指针；
   - 写好 `*ActivationOperation` 后再调用 `QueueUserWorkItem`，避免回调先于出参写入的竞态。
4. **后台线程激活设备**：
   - `CoInitializeEx(NULL, COINIT_MULTITHREADED)`（仅在 `SUCCEEDED(CoInitHr)` 时配对 `CoUninitialize`）；
   - 创建 `MMDeviceEnumerator`，支持：
     - `DEVINTERFACE_AUDIO_RENDER` → `GetDefaultAudioEndpoint(eRender, eConsole, ...)`；
     - `DEVINTERFACE_AUDIO_CAPTURE` → `GetDefaultAudioEndpoint(eCapture, eConsole, ...)`；
     - `\\?\SWD#MMDEVAPI#<endpoint-id>#...` → 提取 `<endpoint-id>` 后调用 `GetDevice`；
     - 其他路径 → 直接调用 `GetDevice`；
   - 调用 `IMMDevice::Activate(&Op->Riid, CLSCTX_ALL, ActivationParams, ...)`，完成后置位状态并调用 `CompletionHandler->ActivateCompleted(Op)`。
5. **代码规范兼容**：
   - 替换 VC10 弃用的 `_wcsicmp`（触发 `C4995`）为静态辅助函数 `KexWcsEqualI`。

### 4. 实现深度与能力边界说明（真实实现 vs 未实现项）

本次修改**不是只返回成功或仅消除报错的空壳（stub）**，而是按微软 Win8+ 异步契约在 Win7 原生 WASAPI 之上实现了真实功能；但对 Win7 内核音频引擎本身不存在的 Win10 专属特性做了如实拒绝：

- **常规播放/录音链路为真实实现（Codex / `cpal` 实际调用路径）**：
  - 后台 MTA 线程调用 Win7 原生 `IMMDeviceEnumerator` + `IMMDevice::Activate`，**真实激活并返回可用 COM 接口**（如 `IAudioClient`），完成后回调 `ActivateCompleted`，并通过 `GetActivateResult` 按引用计数约定返回结果和接口指针；
  - 覆盖普通端点 ID（`GetDevice`）、默认播放/录音接口 GUID（`DEVINTERFACE_AUDIO_RENDER` / `DEVINTERFACE_AUDIO_CAPTURE` → `GetDefaultAudioEndpoint`）与 `\\?\SWD#MMDEVAPI#...` 设备接口路径；
  - 离线单元测试（Test 10）已在本机 Win7 SP1 上真实异步激活默认渲染端点的 `IAudioClient`（`ActivateHr = 0x00000000`），不存在的端点如实返回 `E_NOTFOUND (0x80070490)`。
- **唯一未实现项（如实返回 `E_NOTIMPL`）**：
  - `VAD\Process_Loopback`（`VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK`，Win10 20H1+ 进程级回环内录）：Win7 音频服务无对应能力，因此不伪造成功，记录警告日志并直接返回 `E_NOTIMPL`；
  - 二进制检查确认 `codex.exe` 与 `codex-voice-host.exe` 均未引用 `VIRTUAL_AUDIO_DEVICE` 相关字符串。
- **当前验证边界**：
  - **普通文字对话**：部署后即可直接消除 `codex.exe` 启动时的 `0xc0000139` 崩溃，恢复后端与侧栏正常启动；
  - **语音功能**：底层 `ActivateAudioInterfaceAsync` 打开 Win7 真实音频设备的能力已离线打通，但 Codex 语音模式的端到端录音/播音链路尚未部署实测；若运行期继续触发其他 Win8+ 动态 API，实测时按 VxKex 日志继续排查。

### 5. 修改文件清单

- [`KexDll/redirects.h`](../KexDll/redirects.h)：新增 `mmdevapi -> kxmi`；
- [`00-Common Headers/KxMi.h`](../00-Common%20Headers/KxMi.h)：声明 `ActivateAudioInterfaceAsync`；
- [`01-Extended DLLs/KxMi/mmdevapi.c`](../01-Extended%20DLLs/KxMi/mmdevapi.c)（新增）：实现 `ActivateAudioInterfaceAsync`；
- [`01-Extended DLLs/KxMi/forwards.c`](../01-Extended%20DLLs/KxMi/forwards.c)：新增 `mmdevapi` 14 个非命名序号转发与 4 个 `PRIVATE` COM 入口转发；
- [`01-Extended DLLs/KxMi/kxmi.def`](../01-Extended%20DLLs/KxMi/kxmi.def)：导出 `ActivateAudioInterfaceAsync`；
- [`01-Extended DLLs/KxMi/KxMi.vcxproj`](../01-Extended%20DLLs/KxMi/KxMi.vcxproj)、[`KxMi.vcxproj.filters`](../01-Extended%20DLLs/KxMi/KxMi.vcxproj.filters)：加入 `mmdevapi.c`；
- [`test/ansi-features-test.c`](../test/ansi-features-test.c)：新增 Test 10。

---

## 四、构建与验证结果

### 1. 构建环境与产物

构建期间本机虚存提交余量一度仅约 145 MB，默认 `/MP` 并行编译触发过 `C1060`、`D8040` 及 `mt.exe` 传播注入崩溃（`-1073741819`）。通过干净 WMI 父进程并设置 `_CL_=/MP1` 单进程编译后，**Release x64 与 Release Win32 全部工程均 0 错误、0 警告构建成功**，并由 `KexSetup.vcxproj` 自动打包生成安装包（`7-Zip: Everything is Ok`）。

| 产物 | 大小（字节） | SHA256 |
| --- | --- | --- |
| `D:\project\VxKex-NEXT\KexSetup_Release.exe` | 5,039,842 | `7D6C9AF7B5919CCC1C7518E84D9EE07EA6C79D6B0D386CDF42AE19952F477716` |
| `D:\project\VxKex-NEXT\KexSetup_Release_1.2.3.2463_20261220_2131.exe` | 5,039,842 | `7D6C9AF7B5919CCC1C7518E84D9EE07EA6C79D6B0D386CDF42AE19952F477716` |
| `D:\project\VxKex-NEXT\x64\Release\KxMi.dll` | 28,672 | `C6B62BFAD76DDB0B2A98EF4A95C8F412375325A6007EAA14E89975482B965684` |
| `D:\project\VxKex-NEXT\Release\KxMi.dll` | 26,624 | `089C436F95A5D0449BEB09B2B41B11E62AA157161934B99EA01F6D200070BC50` |
| `D:\project\VxKex-NEXT\x64\Release\KexDll.dll` | 262,144 | `C9BFC2F7FD3C9FF424EE90693CF70CD4D35B9F1DA9109CC51D9033CF87E322CB` |
| `D:\project\VxKex-NEXT\Release\KexDll.dll` | 254,976 | `259B89D42C209EEA248C9C9DB55794E9B0927B78272EC86D36FE5CCB4D564714` |

**回滚基线（上一版安装包）**：
- `D:\project\VxKex-NEXT\KexSetup_Release_1.2.3.2463_20261114_1313.exe`
- SHA256：`E89EC8B81D1853BC405DA517C429349DD0E0B1F3405BF7E490D767E925832E43`

### 2. 导出表核对（`dumpbin /EXPORTS`）

- `x64\Release\KxMi.dll`：`ActivateAudioInterfaceAsync` 已导出，18 个 `mmdevapi.*` 转发齐全（14 个 `@2..@15 [NONAME]` + 4 个 COM 入口），82 个 `[NONAME]` 导出（`userenv` `@104..@219` 完整保留）。
- `Release\KxMi.dll`：`ActivateAudioInterfaceAsync`（`_ActivateAudioInterfaceAsync@20`）已导出，18 个 `mmdevapi.*` 转发齐全，82 个 `[NONAME]` 导出（`userenv` `@104..@219` 完整保留）。

### 3. 静态导入核对（针对新构建 `x64\Release`）

- `codex.exe`（507 项导入）：`[OK] mmdevapi.dll -> kxmi (D:\project\VxKex-NEXT\x64\Release\kxmi.dll) : 1`，`RESULT: static missing = 0, delay-load missing = 0, unverified forwarders = 0`（退出码 0）。
- `codex-voice-host.exe`（288 项导入）：`[OK] mmdevapi.dll -> kxmi (D:\project\VxKex-NEXT\x64\Release\kxmi.dll) : 1`，`RESULT: static missing = 0, delay-load missing = 0, unverified forwarders = 0`（退出码 0）。

### 4. 离线单元测试（`test\ansi-features-test.exe`，WMI + `chcp 437`）

- Test 1–8、Test 9（`KexDll in use: D:\project\VxKex-NEXT\x64\Release\KexDll.dll`）、Test 10（`KxMi in use: D:\project\VxKex-NEXT\x64\Release\KxMi.dll`）全部通过：**113 `[PASS]`，0 `[FAIL]`，`ALL TESTS PASSED SUCCESSFULLY! (failures = 0)`**；
- Test 10 关键实测输出：
  - 参数校验（`E_POINTER` / `E_INVALIDARG`）及 `VAD\Process_Loopback`（`E_NOTIMPL`）均通过；
  - Case A（不存在的端点）：`GetResultHr=0x00000000 ActivateHr=0x80070490`（`E_NOTFOUND`）；`QueryInterface` 支持 `IUnknown` / `IActivateAudioInterfaceAsyncOperation` / `IAgileObject`，拒绝无关 IID（`E_NOINTERFACE`）；
  - Case B（默认渲染端点 `DEVINTERFACE_AUDIO_RENDER`）：`GetResultHr=0x00000000 ActivateHr=0x00000000 Interface=00000000004AA090`（真实异步激活了 `IAudioClient`）。
- 注：本轮未单独重跑独立 ConPTY 回归测试（本次未改动 `KxBase` / ConPTY 代码）；Win32 版本仅做了编译与导出表核对，未运行离线测试。

---

## 五、部署与实机验收记录（2026-12-20 已验收通过）

1. **安装部署已核验**：用户已运行 [`D:\project\VxKex-NEXT\KexSetup_Release.exe`](../KexSetup_Release.exe)（SHA256 `7D6C9AF7B5919CCC1C7518E84D9EE07EA6C79D6B0D386CDF42AE19952F477716`）完成安装。核对已安装的 4 个 DLL 哈希与构建产物 100% 一致：
   - `C:\Program Files\VxKex\Kex64\KxMi.dll`：`C6B62BFAD76DDB0B2A98EF4A95C8F412375325A6007EAA14E89975482B965684`
   - `C:\Windows\System32\KexDll.dll`：`C9BFC2F7FD3C9FF424EE90693CF70CD4D35B9F1DA9109CC51D9033CF87E322CB`
   - `C:\Program Files\VxKex\Kex32\KxMi.dll`：`089C436F95A5D0449BEB09B2B41B11E62AA157161934B99EA01F6D200070BC50`
   - `C:\Windows\SysWOW64\KexDll.dll`：`259B89D42C209EEA248C9C9DB55794E9B0927B78272EC86D36FE5CCB4D564714`
2. **VxKex 日志核验**：部署后最新日志 `C:\Users\liusj\AppData\Local\VxKex\Logs\codex-00134422475926064477-316.vxl`（`2026-12-20 21:39:52`）显示 `[1] Hard errors: (none)`，`0xc0000139` / `ActivateAudioInterfaceAsync` 缺失错误已彻底消除。
   - 注：日志 `[2]` 栏仍出现非致命可选动态加载 `processmodel.dll`（`STATUS_DLL_NOT_FOUND 0xc0000135`），不影响 Codex 启动与正常使用。
3. **用户实机验收**：不回退扩展版本，用户确认 Codex 插件（`26.1215.41732-win32-x64`）在 VS Code 中正常工作。
4. **未覆盖项与回滚基线**：
   - Codex 语音模式的端到端录音/播音链路本轮未单独实测；
   - 回滚基线保留：`KexSetup_Release_1.2.3.2463_20261114_1313.exe`（SHA256 `E89EC8B81D1853BC405DA517C429349DD0E0B1F3405BF7E490D767E925832E43`）。
