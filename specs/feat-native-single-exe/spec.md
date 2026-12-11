# 功能规格: 原生单文件绿色版

## 背景

旧实现是 C# 界面加一个 C 启动器：Win7 用 .NET 2.0 版，Win8 以上用 .NET 4 版，入口负责选择。交付要带三个 exe 和三个 dll，而且「装 .NET 的工具自己依赖 .NET」本身就是矛盾。

## 目标

- 交付一个 exe，拷到任意目录或 U 盘即可运行。
- Windows 7 全版本到 Windows 11、32 位与 64 位系统都直接进界面。
- 不依赖 .NET 运行时，不要求启用 .NET 3.5。

## 方案

| 组成 | 说明 |
| --- | --- |
| `native/*.c` | C + Win32 实现全部界面与逻辑，i686 编译，静态链接，mingw 约 90 KB、VS 约 170 KB |
| `native/app.manifest` | 内嵌清单：requireAdministrator、通用控件 6、DPI 感知、Win7~Win11 兼容 |
| `native/mingw-no-manifest.specs` | 去掉 gcc 默认清单，避免与项目清单重复 |

功能与旧实现一一对应：

- 计划规则、包元数据、下载地址不变。
- 下载仍走 HTTPS 失败回退 HTTP、最小体积校验、`.downloading` 临时文件。
- 退出码识别 0 / 3010 / 2359302 / 5100 / 0x80240017。
- RunOnce 续跑最多 5 次，日志仍在 `%TEMP%\NetFx48Installer.log`。
- 界面布局、文案、按钮行为保持原样。

## 构建与验证

- `tools\build-native.ps1` 编译 GUI 与 `netfx48-check.exe`；`-Deploy` 复制到 `deploy` 并清掉旧的托管产物。
- `verify.ps1` 构建单文件、运行 45 项规则测试、检查交付产物。
- UI 可用 `-Preview` 构建免管理员版本做截图检查，不影响正式产物。

## 工程结构

- `NetFx48Installer.sln` 只包含两个 Visual Studio 工程（源码是 C）：主程序（Windows 子系统）与 `netfx48-check`（控制台，规则测试与抓包自检）。
- 旧 C# 实现已移除，源码备份在 `%TEMP%\NetFx48Installer-csharp-backup-*.zip`。
