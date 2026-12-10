# 功能规格: 单一入口启动器

## 背景

界面用 WinForms 编译，.NET 2.0 版只能在装了 CLR 2.0 的系统上启动，.NET 4 版只能在装了 CLR 4 的系统上启动。Windows 7 自带前者，Windows 8 及以上自带后者，原来是靠人工记住「未启用 .NET 3.5 就跑 bat」。

## 目标

- 交付目录只暴露一个 `NetFx48Installer.exe`，双击即可进界面。
- 覆盖 Windows 7 全版本（含 RTM）到 Windows 11、32 位与 64 位系统。
- 不要求用户在 Win8 以上启用 .NET 3.5，不要求使用命令行。

## 方案

| 组成 | 说明 |
| --- | --- |
| `NetFx48Installer.exe` | C 写的原生启动器，32 位，不依赖 .NET，只做选择和拉起 |
| `NetFx48Installer.Net20.exe` | 现有界面，目标 .NET 2.0，给 Win7 |
| `NetFx48Installer.Net4.exe` | 同一份源码，目标 .NET 4.0，给 Win8 及以上 |

选择规则：

1. 系统主版本大于 6，或等于 6 且次版本不小于 2（Win8 起），优先 .NET 4 界面。
2. 否则优先 .NET 2.0 界面。
3. 首选运行时缺失时回退到另一个；两个都缺失时弹提示，指向 `NetFx48Installer.bat`。

运行时判断不看注册表值，直接检查 `%WINDIR%\Microsoft.NET\Framework\v2.0.50727\mscorwks.dll` 与 `%WINDIR%\Microsoft.NET\Framework\v4.0.30319\clr.dll`，避免只有空注册表键的误判。

## 约束

- 启动器以普通权限运行，不触发额外的 UAC；管理员确认仍由界面清单触发。
- 启动器为 32 位 PE，子系统版本 6.01，避免文件名含 Installer 被系统安装包检测误判。
- 命令行参数原样透传，`/resume` 续跑不受影响。
- `.NET 4` 界面引用 .NET 2.0 的三个依赖 dll，CLR 4 可以正常加载。

## 验收

- `NetFx48Installer.exe /probe` 输出系统版本、两个运行时是否存在、选中的界面路径。
- `verify.ps1` 生成启动器与两个界面，24 个测试全部通过。
- 在 64 位 Win10/11 上判断结果为 `.NET 4` 界面；Win7 为 `.NET 2.0` 界面。
