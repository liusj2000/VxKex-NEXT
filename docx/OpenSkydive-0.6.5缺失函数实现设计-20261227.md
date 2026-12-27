# VxKex-NEXT 实现设计：支持 Open Skydive 0.6.5

**日期**：2026-12-27
**状态**：用户已确认。A～E 已编码，64 位和 32 位测试通过，已安装并通过验收，只差一次真实的休眠和唤醒
**依据**：《Win7 缺失 API 记录》（`F:\open-skydive\docs\win7`）。文中行号对应 VxKex-NEXT 提交 81ad5f4

## 结论

Open Skydive 在改动之前就能运行，这些改动不是启动的前提。A～E 已全部实现，F 按确认结果不做：

| 批次 | 内容 | 所在模块 | 好处 |
|---|---|---|---|
| 一 | A. 休眠/唤醒通知 | KxMi、KxUser | 支持回调和仅收消息的窗口；同时修正一个返回值错误（对 Open Skydive 的影响见 A 节的更正） |
| 一 | B. DPI 函数只查找一次 | KxUser | 消除误调用主程序函数的隐患，减少大量日志 |
| 一 | C. `FlsGetValue2` | KxBase | 6 个组件都会查找它，实现很小 |
| 二 | D. `IsUserCetAvailableInEnvironment` | KxBase | 如实回答“没有” |
| 二 | E. `MFTEnum2` | KxDx | 能枚举视频编解码器 |
| 不做 | F. `GetNetworkConnectivityHint` | KxNet | 好处小，要新增整个 iphlpapi 的转发 |

明确不做的见“不实现的函数”。其中 `VirtualAlloc2` 补上反而会让程序出错。

## 实现原则

- Win7 能得到真实结果的，才实现。
- Win7 没有对应功能时，返回新系统在“没有”时的结果，不返回假句柄，不谎报成功。
- 不改变现在工作正常的调用者走的路径。
- 每个函数都有测试，检查行为，x64 和 Win32 都运行。

## A. 休眠/唤醒通知

### 现状

| 位置 | 问题 |
|---|---|
| `KxMi\powrprof.c:16` | `PowerRegisterSuspendResumeNotification` 是占位，总是失败 |
| `KxUser\pwrnotfy.c:14` | `RegisterSuspendResumeNotification` 把 `DEVICE_NOTIFY_WINDOW_HANDLE` 原样传给只接受回调的函数，必然失败 |
| 同上 | 声明为返回 `BOOL`，成功时返回 `TRUE`。真正的函数返回 `HPOWERNOTIFY`，调用者会拿 1 当句柄去取消 |
| `KxUser.h:512` | 声明同样要改 |

注册回调函数的程序，或用仅收消息的窗口注册的程序，收不到系统广播，注册失败就等于没有通知。

**更正（12-27 安装后实测）**：Electron 45 的电源消息窗口 `Base_PowerMessageWindow` 是顶层窗口，能直接收到系统广播。原先认为它用仅收消息的窗口，是错的。因此 Open Skydive 不依赖这项修改，好处在于返回值正确，以及支持其他程序。

### 做法

Win7 会向所有顶层窗口广播 `WM_POWERBROADCAST`。沿用同一文件里“电源模式通知”已有的结构：每次注册建一个线程和一个隐藏窗口。不同之处：

| 项目 | 电源模式通知（已有） | 休眠/唤醒（新增） |
|---|---|---|
| 窗口 | `HWND_MESSAGE` | **隐藏的顶层窗口**，否则收不到广播。样式 `WS_POPUP`，扩展样式 `WS_EX_TOOLWINDOW \| WS_EX_NOACTIVATE`，不显示 |
| 处理的消息 | `PBT_POWERSETTINGCHANGE` | 只处理 `PBT_APMSUSPEND`(4)、`PBT_APMRESUMESUSPEND`(7)、`PBT_APMRESUMEAUTOMATIC`(0x12) |
| 停止线程 | 原为 `WM_CLOSE`，现在两种通知共用右边的做法 | 自定义消息 `WM_APP + 1`；忽略 `WM_CLOSE`。顶层窗口可能收到 `taskkill` 等外部程序发来的关闭消息，不能因此停掉通知 |

### 函数行为

`PowerRegisterSuspendResumeNotification(Flags, Recipient, RegistrationHandle)`：

| 情况 | 结果 |
|---|---|
| `Flags` 不是 `DEVICE_NOTIFY_CALLBACK`，或任一指针、回调为空 | `ERROR_INVALID_PARAMETER` |
| 进程没有加载 user32，或调用者持有加载器锁（即在 `DllMain` 里） | `ERROR_NOT_SUPPORTED`，与改动前相同（原因见下） |
| 不能建窗口或线程 | 实际的错误代码，输出句柄为空 |
| 成功 | `ERROR_SUCCESS`；事件发生时在后台线程上调用 `Callback(Context, 事件, NULL)` |

不为控制台程序主动加载 user32：微软文档说明，控制台程序加载 user32 后，不再收到注销和关机的控制台事件。esbuild 这类程序本来就忽略注册失败，保持现状更安全。实测 Win7 上加载 `KxMi.dll` 本身就会带入 user32，所以这个检查目前不会起作用，只作为保护。

调用者持有加载器锁时，新线程无法启动，等待它会死锁，所以也返回“不支持”。

`PowerUnregisterSuspendResumeNotification(Handle)`：句柄不在登记表里返回 `ERROR_INVALID_HANDLE`；否则停止线程并释放。返回后不再回调。在回调里取消自己时不等待，避免死锁。

`RegisterSuspendResumeNotification(Recipient, Flags)`（KxUser，返回 `HPOWERNOTIFY`）：

| 情况 | 结果 |
|---|---|
| `DEVICE_NOTIFY_CALLBACK` | 转给上面的函数。失败返回 `NULL` 并设置错误代码 |
| `DEVICE_NOTIFY_WINDOW_HANDLE`，窗口无效 | `NULL`，`ERROR_INVALID_WINDOW_HANDLE` |
| 同上，目标是仅收消息的窗口或子窗口 | 收到广播后转发 `WM_POWERBROADCAST` 给它 |
| 同上，目标是顶层窗口 | 返回有效句柄，但不转发。它已经直接收到广播，再转发会重复 |
| 其他标志 | `NULL`，`ERROR_INVALID_PARAMETER` |

转发用 `SendMessageTimeoutW`，带 `SMTO_ABORTIFHUNG`，最多等 1.5 秒。系统进入休眠前只给程序很短的时间，用 `PostMessage` 可能来不及处理。

取消窗口注册时**不等待**后台线程：调用者多半就在目标窗口的线程上，而后台线程可能正等它处理消息。只标记停止，由后台线程自己释放。目标窗口已经销毁时停止转发。

`UnregisterSuspendResumeNotification(Handle)`：成功返回 `TRUE`；无效句柄返回 `FALSE` 和 `ERROR_INVALID_HANDLE`。

在比 Win7 新的系统上，两组函数都直接调用系统自己的实现。

### 改动文件

- `KxMi\powrprof.c`：把现有线程、登记表改为两种通知共用，新增上述函数。`LoadUser32` 的函数表按需增加。
- `KxMi.h`、`kxmi.def`：新增只给 KxUser 用的 `KxMiRegisterSuspendResumeWindow`。因此 KxUser 和 KxMi 必须一起更新。
- `KxUser\pwrnotfy.c`、`KxUser.h`：修正返回类型和两种标志的处理。

## B. DPI 函数只查找一次

### 现状

`KxUser` 的 `scaling.c`（13 处）、`sysmetrc.c`（2 处）、`pointer.c`（8 处）每次调用都执行“加载系统文件、查找新函数、释放”。Win7 上永远找不到。shcore.dll 在 Win7 不存在，此时会用空句柄调用 `GetProcAddress`，查到的是主程序的导出表。

另外，`GetDpiForWindow` 用系统的 `GetDpiForMonitor` 成功返回时，没有释放 shcore（`scaling.c:455` 附近）。

### 做法

`scaling.c:616` 的 `GetNewerUser32Function` 已经是正确写法：不是新系统就直接返回空，加载失败也返回空。把它扩展为整个 KxUser 共用：

```c
FARPROC GetNewerFunction(
	IN	PCWSTR	DllName,		// L"user32.dll" 或 L"shcore.dll"
	IN	PCSTR	FunctionName);
```

- Win7 上立即返回空：不加载、不查找、不写日志。
- 新系统上，两个系统文件各只加载一次并一直保留，保证返回的指针有效。
- 加载失败时不调用 `GetProcAddress`。

原设计让每个调用处再缓存一次函数地址。编码时去掉了：Win7 上用不到，新系统上也只省一次查找，代码却要多 23 个静态变量。

23 处全部改用它，查不到之后的 Win7 处理保持不变。

### 改动文件

`KxUser\loadsyslib.c`、`scaling.c`、`sysmetrc.c`、`pointer.c`、`kxuserp.h`。不改变任何导出。

## C. `FlsGetValue2`

行为与 `FlsGetValue` 相同，但不修改线程的最后错误代码。微软的 `TlsGetValue2` 文档这样描述对应的 TLS 函数；`FlsGetValue2` 的文档页没有找到，按同样规则实现。

```c
KXBASEAPI PVOID WINAPI FlsGetValue2(
	IN	ULONG	FlsIndex)
{
	ULONG LastError = GetLastError();
	PVOID Value = FlsGetValue(FlsIndex);	// 成功时也会把错误代码清零
	SetLastError(LastError);
	return Value;
}
```

- 无效的索引返回空，错误代码不变。
- 顺带实现 `TlsGetValue2`，写法相同。目前没有发现本程序调用它。
- 改动文件：`KxBase\thread.c`、`kxbase.def`、`KxBase.h`。`api-ms-win-core-fibers` 已经指向 kxbase，不用增加重定向。

## D. `IsUserCetAvailableInEnvironment`

判断当前环境能否使用硬件影子堆栈。Win7 内核没有这项功能，准确答案就是没有。

- 任何参数都返回 `FALSE`。
- V8 在函数缺失和返回 `FALSE` 时走同一条路，不会改变现有行为。
- 改动文件：`KxBase\process.c`、`kxbase.def`、`KxBase.h`。

## E. `MFTEnum2`

比 `MFTEnumEx` 多一个属性参数，可以指定显卡。

| 情况 | 结果 |
|---|---|
| 输出指针为空 | `E_POINTER` |
| 属性为空 | 直接调用 `MFTEnumEx` |
| 属性里有 `MFT_ENUM_ADAPTER_LUID`，但标志没有要求硬件组件 | `E_INVALIDARG`（微软文档规定，编码时补上） |
| 同上，标志只要求硬件组件 | Win7 不能把硬件编解码器对应到显卡。返回 `S_OK`、数量 0、列表为空 |
| 同上，标志同时要求硬件和软件组件 | 去掉硬件标志后调用 `MFTEnumEx`，软件组件与显卡无关 |
| 其他属性 | 忽略，调用 `MFTEnumEx` |

没有匹配时返回 `S_OK` 和 0 个，这与文档一致。实测 Win7 的 `MFTEnumEx` 也是这样。

Windows 的 N 版没有 `mfplat.dll`，所以不静态导入，第一次调用时才取 `MFTEnumEx`。`MFT_ENUM_ADAPTER_LUID` 的值取自 Wine 的头文件，并在 `electron.exe` 中找到了相同的字节。

改动文件：`KxDx\mfplat.c`、`kxdx.def`。`MFPlat` 已经指向 kxdx，不需要新文件。

## F. `GetNetworkConnectivityHint`（不做）

返回网络级别、是否按流量计费等信息。Chromium 在函数缺失时按“未知”处理并改用旧方法，工作正常。

如果要做：

- 级别用 Win7 的网络列表管理器得到：没有连接、仅本地、可上网。
- 计费信息 Win7 没有，返回“未知”，不能写成“不限流量”。
- 要在 `redirects.h` 把 `iphlpapi` 指向 KxNet，并转发它的全部导出。iphlpapi 使用很广，转发漏一个就会让别的程序启动失败。

风险大于好处，**已确认不做**。

## 不实现的函数

| 函数 | 原因 |
|---|---|
| `VirtualAlloc2` | V8 只要看到它和已有的 `MapViewOfFile3`、`UnmapViewOfFile2`，就会使用内存占位符。Win7 内核不支持，程序会出错。要做就必须完整模拟占位符，用户态难以保证正确 |
| `NtCreateWaitCompletionPacket` 等 3 个 | 需要内核对象。Go 发现它们存在就会依赖它们，假实现会导致卡死 |
| `DCompositionWaitForCompositorClock` 等 3 个 | Win7 的桌面合成器没有对应的时钟 |
| `CreateDirect3D11DeviceFromDXGIDevice` | 它只为 WinRT 的窗口捕获服务，Win7 没有该组件 |
| `MFCreateSensorActivityMonitor`、WebAuthn 的 2 个 | Win7 没有对应的系统组件，调用者会正确处理“没有” |
| `RtlDisownModuleHeapAllocation` | 用途没有查明，缺失也没有造成问题 |

## 测试

新增 `test\skydive-api-test.c`，加入现有的 `test\win7-missing-api-build.cmd`。

| 对象 | 检查内容 |
|---|---|
| A 回调注册 | 各种无效参数；向隐藏窗口发送 3 种事件，回调收到且参数正确；其他电源消息不回调；`WM_CLOSE` 后仍能收到；取消后不再回调；在回调里取消自己；重复取消 |
| A 窗口注册 | 仅收消息的窗口收到一次；顶层窗口不重复；目标窗口销毁后不崩溃；目标线程忙时取消不死锁；返回值是能取消的句柄 |
| A 控制台程序 | 没有加载 user32 时返回 `ERROR_NOT_SUPPORTED`，之后 user32 仍未加载 |
| B | 测试程序自己导出 4 个同名的假函数，确认不会被调用；各函数的返回值与系统的显示设置一致；连续调用 1 万次，记录耗时 |
| C | 正常值、空值、无效索引；最后错误代码前后不变；多线程各自的值 |
| D | 返回 `FALSE` |
| E | 与 `MFTEnumEx` 的结果一致；指定显卡时的各种标志；没有匹配时的返回值；内存能正常释放 |

模拟事件只能检查转发。真正的休眠和唤醒要在能休眠的电脑上做一次，虚拟机不一定支持。

现有的全部测试也要重新运行。

### 结果（2026-12-27）

- 完整编译：x64 和 Win32 都是 0 警告、0 错误。
- 新测试 `skydive-api-test`：两种架构各 121 项通过，0 失败。
- 不使用 user32 的控制台程序：各 2 项通过，1 项跳过（加载 KxMi 时 user32 已被带入）。
- 用 `docx\vxkex-check-imports.ps1` 核对 Electron：静态导入缺失 0 个；延迟加载只缺 COMCTL32 的 345 号，与 VxKex 无关。
- 原有的 6 组测试：两种架构全部通过，0 失败。
- 用同一测试检查已安装的旧版，两种架构都确认它会误调用测试程序里的假函数。
- `GetDpiForMonitor` 调用 1 万次：新版 24 毫秒（x64）。旧版因为误调用了假函数，没有可比的数据。
- 与已安装版相比，导出没有减少。只增加 `FlsGetValue2`、`TlsGetValue2`、`IsUserCetAvailableInEnvironment`、`MFTEnum2` 和内部函数 `KxMiRegisterSuspendResumeWindow`。
- 在已启用 VxKex 的进程里**还没有测**：进程中已有旧的 KxMi，新的 KxUser 加载不了。要整套安装后再测。

## 安装包

`D:\project\VxKex-NEXT\KexSetup_Release_1.2.3.2463_20261227_1901.exe`，SHA256 `9362991E6C3DEAD48924D0BD76396539D5A5A4BC7A4912CBF5982D45F515B147`。包内 40 个 DLL 与编译结果一致。没有运行过。

安装前关闭使用 VxKex 的程序（VS Code、PowerShell 7 等），安装后重启电脑：新旧 DLL 混用时，KxUser 会加载失败。回滚用 `KexSetup_Release_1.2.3.2463_20261225_1321.exe`。

> 更新：请改装 `KexSetup_Release_1.2.3.2463_20261227_2020.exe`。它包含本文的全部修改，另外加上 WebView2 159 的启动修正。

## 安装后的验收

1. 把 `test\win7-missing-api\skydive-x64.exe` 复制到 `%TEMP%`，对 `C:\Program Files\VxKex\Kex64` 运行；32 位版对 `Kex32` 运行。
2. 运行 Open Skydive：窗口、截屏、语音合成正常，`npm run test:desktop` 通过。
3. 日志里不再有 DPI 函数的反复警告。
4. 休眠再唤醒一次，程序停止按键说话并更新托盘状态。
5. 再运行 VS Code、PowerShell 7、BetterSPICE，确认没有退步。

## 风险

| 风险 | 应对 |
|---|---|
| 隐藏的顶层窗口被别的程序枚举到，或影响程序退出 | 不显示、不进任务栏、忽略 `WM_CLOSE`；`WM_QUERYENDSESSION` 总是同意；测试进程能正常退出 |
| 休眠通知生效后，其他 Chromium、Electron 程序行为改变 | 这是它们在新系统上的正常行为，但以前没在 Win7 上走过。安装后验收第 5 步检查 |
| 有程序把旧返回值 `TRUE` 当作结果 | 句柄同样非零，判断成功的代码不受影响 |
| KxUser 改动影响所有程序 | 只改查找方式，不改结果；测试比较改动前后的返回值 |
| `FlsGetValue2` 出现后，C 运行库改走新路径 | 语义与旧函数相同，仅少改错误代码；6 个组件都在本程序中，可以直接验证 |

## 不改动系统的约定

- 只编译和运行测试，没有覆盖已安装的 VxKex，没有改 IFEO 和版本伪装设置。
- 新版由用户自己安装。
- 工作区里已有的未提交改动（`docx/当前工作.md`、`test/win7-apiset-test.cpp`、`f294.mjs`）不属于本次工作，没有动，也没有混进提交。

## 安装后的验收结果（2026-12-27）

装的是 `KexSetup_Release_1.2.3.2463_20261227_2020.exe`，已装 DLL 与编译结果逐个核对一致。

- 新测试对已安装的文件运行，进程本身也启用了 VxKex：两种架构各 121 项通过，0 失败。
- Open Skydive：`test:desktop`、`test:moon`、`test:setup`、`test:dual-brain` 通过；单元测试与旧版结果相同（1871 通过，0 失败，31 取消，13 跳过）。
- 休眠和唤醒（模拟广播，发给测试进程的全部顶层窗口）：Electron 各报告一次，没有重复。真实的休眠还没有做。
- BetterSPICE 的日志里，DPI 函数和 `FlsGetValue2` 的反复警告已消失。
- VS Code 和 PowerShell 7 在新版下正常运行，安装后没有程序崩溃记录。
