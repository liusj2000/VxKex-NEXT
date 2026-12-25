# PowerShell 7 缺少的系统组件对应关系：原因与实现设计

**日期**：2026-12-25
**状态**：已实现，x64 和 32 位测试通过，等待用户安装

## 问题

在 Windows 7 上用 PowerShell 7.6.7 运行 `Get-Acl`，报错：

```text
Unable to load DLL 'api-ms-win-core-processsecurity-l1-1-0.dll' or one of its dependencies
```

`api-ms-win-…` 和 `ext-ms-win-…` 不是真正的文件，而是新系统里的组件名，由系统转到实际的 DLL。Windows 7 不认识新的组件名，由 VxKex 的对应表 `KexDll\redirects.h` 转换。表里没有的名字就会加载失败。

函数本身 Windows 7 都有，缺的只是名字的对应关系，所以不需要写新函数。

## 核对范围

逐个核对了 PowerShell 7 安装目录里全部托管 DLL 声明的系统函数，并搜索了原生 DLL 里的组件名。`Get-Acl` 用到的组件不止报错的那一个，补上第一个后还会卡在 `security-provider`，所以一次补齐：

| 组件名（省略版本号） | 对应到 | 用到的函数 | 受影响的功能 |
|---|---|---|---|
| `api-ms-win-core-processsecurity` | `kxbase` | `OpenProcessToken` | `Get-Acl`、`Set-Acl` |
| `api-ms-win-security-provider` | `kxadvapi` | `GetNamedSecurityInfo`、`SetNamedSecurityInfo` | `Get-Acl`、`Set-Acl` |
| `api-ms-win-security-lsapolicy` | `kxadvapi` | `LsaFreeMemory` | 中央访问策略 |
| `api-ms-win-downlevel-advapi32` | `kxadvapi` | `OpenProcessToken`、`AdjustTokenPrivileges`、`PrivilegeCheck`、`LookupPrivilegeValue` | `Restart-Computer`、`Stop-Computer` 等 |
| `api-ms-win-security-cpwl` | `kxadvapi` | `CreateProcessWithLogonW` | `Start-Process -Credential` |
| `ext-ms-win-rtcore-ntuser-window-ext` | `kxuser` | `SendMessageTimeout` | 修改环境变量后通知其他程序 |
| `ext-ms-win-ntuser-dc-access-ext` | `kxuser` | `GetDC`、`ReleaseDC` | 控制台宿主 |
| `ext-ms-win-ntuser-keyboard` | `kxuser` | `SendInput` | 控制台宿主 |
| `ext-ms-win-advapi32-safer` | `kxadvapi` | `Safer…` 系列 | `getfilesiginforedist.dll`（读取文件签名） |
| `api-ms-win-core-comm` | `kxbase` | 串口函数 | `System.Data.SqlClient.dll` 中出现 |

“受影响的功能”一栏中，只有 `Get-Acl` 和 `Set-Acl` 实际运行过，其余按函数用途推断。

## 设计要点

- 对应到 `kxadvapi`、`kxbase`、`kxuser`，不直接对应到系统 DLL。它们包含系统 DLL 的函数，还带有 VxKex 的补充实现，例如固定令牌句柄。
- 装有 IE11 的 Windows 7 自带 `api-ms-win-downlevel-advapi32-*.dll` 文件。加上对应关系后，启用 VxKex 的程序改用 `kxadvapi`。已核对 `kxadvapi` 包含 `advapi32` 的全部有名字的函数（两种架构），不会因此缺函数。

## 没有处理的

- `advapi32!LsaQueryCAPs` 和 `AddScopedPolicyIDAce`：Windows 8 的“中央访问策略”。Windows 7 没有这项功能，不加空壳函数。普通的 `Get-Acl`、`Set-Acl` 用不到。
- `D3DCompiler_47_cor3.dll` 中出现的 3 个窗口组件名：只是文件里出现了名字，没有查证是否会用到，也没有遇到问题。
- `amsi.dll`（杀毒扫描接口）、`ComputeCore.dll`（容器）：Windows 7 没有对应功能。缺少时 PowerShell 7 仍能正常启动和使用。

## 测试

`test\win7-apiset-test.cpp`，由 `test\win7-missing-api-build.cmd` 编译和运行。

- **安装前**：直接包含真正的 `redirects.h`，按 KexDll 的规则查名字，加载刚编译的 DLL，并真正调用每组函数。例如给临时文件加上“Everyone 可读”的权限再读回核对。还检查整张表有没有重复的名字、新名字会不会写不下。
- **安装后**：参数 `/installed` 改为按组件名加载，验证 KexDll 的实际转换。必须从已启用 VxKex 的程序里启动。
- **实际命令**：编译前在 PowerShell 7 里临时模拟过这些对应关系，`Get-Acl`（文件和注册表）、`Set-Acl` 均成功，结果与 `icacls` 一致。

## 结果

- 完整编译 x64 和 32 位均为 0 错误 0 警告。
- 新测试两种架构各 75 项全部通过。原有 5 组测试两种架构各 657 项（244、155、51、162、45）全部通过。
- 新安装包：`KexSetup_Release_1.2.3.2463_20261225_1321.exe`，10,319,246 字节，SHA256 `80CF7182135E41E35626B0C95C52C142D83232904DB9EA3AFAD8933EA6CC66BF`。解包核对过，程序文件与编译结果或仓库里的预编译文件一致。
- **还没有验证**：安装后 KexDll 的实际转换，以及没有模拟的 `Get-Acl`。安装后运行 `/installed` 测试和 `Get-Acl`、`Set-Acl`。

## 测试时发现

`D:\project\VxKex-NEXT` 文件夹带有“低完整性”标记（用 `icacls` 查看，显示 `Low Mandatory Level`），下面的文件都继承它。放在里面的程序启动后权限受限，不能写 `%TEMP%`，也不能用其他账户启动程序。所以新测试先复制到 `%TEMP%` 再运行。标记的来源没有查，也没有改动。
