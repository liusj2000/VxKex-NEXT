本版修复了 **Windows 7 SP1 x64** 上两个 VS Code 扩展升级后无法启动的问题。遇到 Codex 提示检查连接，或 Claude Code 无法检查文件夹信任状态并报错 `3221225785` 的用户，建议升级到本版。

## 本次修复

### Codex 26.1215.41732

修复 `codex.exe` 和 `codex-voice-host.exe` 因缺少 `ActivateAudioInterfaceAsync` 在启动时退出，导致侧栏显示 “ChatGPT hit a snag / Check your connection” 的问题。VxKex 现通过 Windows 7 原生 WASAPI 异步激活音频设备，保留系统 `mmdevapi.dll` 原有导出。

### Claude Code 2.1.353

修复后台程序因缺少 `GetAppContainerNamedObjectPath` 无法启动，导致侧栏提示 “Claude Code couldn’t check whether this folder is trusted” 的问题。更新后，扩展可以正常查询工作区信任状态，原有的信任检查和权限设置保持不变。

## 验证与限制

- 两款扩展均已在 Windows 7 SP1 x64 上通过实机启动验证。Claude Code 的版本、帮助和工作区信任检查均正常返回。
- x64 和 Win32 构建均为 0 错误、0 警告。x64 离线测试 134 项全部通过，Win32 仅验证了构建和导出。
- 已验证默认音频输出设备的异步激活。Codex 语音录制与播放尚未完成端到端测试，暂不支持进程级音频回环录制。
- 本版支持根据有效的 AppContainer SID 生成命名对象路径，Windows 7 仍不具备原生 AppContainer 隔离能力。

## 下载与安装

从本页 **Assets** 下载 `KexSetup_Release.exe`，保存工作并退出 VS Code，以管理员身份运行安装包。按安装提示完成更新后，重新打开 VS Code。

| 项目 | 内容 |
| --- | --- |
| 构建版本 | `1.2.3.2463_20261220_2157` |
| 文件大小 | 5,041,227 字节 |
| SHA256 | `6D46073BC9BA08CE8C14ABF5378DBDDDA8AA1D771912A47F9272EC094437B3C2` |

[查看自 2026 年 11 月 14 日版以来的全部改动](https://github.com/liusj2000/VxKex-NEXT/compare/4cb04a1fdbd820558277fa7360dd9e86e8118003...789c7ef4d9d66f78c4bdc750d6aa610f68d7627f)
