# NetFx48Installer

.NET Framework 4.8 检测与安装工具，单个原生 exe（约 85–175 KB，取决于编译器），不依赖 .NET 运行时。缺包时自动从微软官方地址下载，也可以把安装包放进 `packages` 目录完全离线使用。Windows 7 全版本（含 RTM、Server 2008 R2）到 Windows 11，32 位与 64 位系统都是双击 `deploy\NetFx48Installer.exe` 直接进界面。

## 为什么是原生程序

这个工具要处理的，正是「系统里 .NET 版本不对或缺失」的机器，所以它自己不能先要求某个 .NET 版本。

现实是各系统自带的 .NET 并不统一：Win7 自带 2.0/3.5，Win8 以后自带 4.x，而且 Win8 之后 3.5 默认不启用。托管程序只能二选一——面向 2.0，Win8 以上要先开启 3.5；面向 4.x，Win7 又要先装 4.x。无论选哪边，都会绕回「装 .NET 之前先得有 .NET」。

早期版本就是被这件事逼成了两套界面加一个批处理入口去挑版本，而 Win8 未启用 3.5 时，连这个入口本身都跑不起来。现在界面和逻辑全部用 C + Win32 实现，一个 exe 覆盖 Win7 RTM 到 Win11，不依赖任何 .NET 版本，体积不到 200 KB。

## 目录结构

```text
NetFx48Installer.sln                      Visual Studio 解决方案（C 源码，Win32 工程）
├─ native/                                源码：C + Win32，产出单个 exe
│  ├─ main.c                              入口、参数、日志路径
│  ├─ ui.c                                窗口、步骤列表、进度、续跑
│  ├─ domain.c                            包目录与安装计划规则
│  ├─ probe.c                             注册表、权限、补丁、磁盘探测
│  ├─ install.c                           本地包查找、调用 wusa/安装程序
│  ├─ download.c                          WinHTTP 下载与完整性校验
│  ├─ support.c                           日志与 RunOnce 续跑
│  ├─ check.c                             45 项规则测试与控制台自检
│  ├─ NetFx48Installer.vcxproj            主程序工程（Windows 子系统）
│  ├─ NetFx48Check.vcxproj                自检与规则测试工程（控制台）
│  └─ app.rc / app.manifest               资源与清单（管理员权限、通用控件 6；Debug 用 app.preview.*）
├─ deploy/                                交付目录：exe、旧版批处理、可选的离线安装包
├─ tools/                                 构建、发布与补丁下载脚本
├─ specs/                                 需求与方案文档
└─ verify.ps1                             一键构建 + 规则测试 + 产物检查
```

## 使用

双击 `deploy\NetFx48Installer.exe`，通过管理员确认后点「开始安装」。

- 界面显示系统信息、本次步骤、下载百分比和安装用时。
- 需要重启时会提示并自动记住进度，重启登录后自动继续（会弹一次管理员确认），最多自动续跑 5 次；如果自动启动被拦下，重新打开程序会提示接着装。
- 联网时自动下载缺失的安装包；完全离线时把它们放进 exe 同级的 `packages` 目录，程序优先使用本地文件。
- 诊断：`NetFx48Installer.exe /check` 弹出系统信息与安装计划（同样需要管理员确认）。

`deploy\NetFx48Installer.bat` 是旧版批处理，保留作兜底，不再维护。

## 安装流程

1. 检测系统版本、架构、.NET Release、管理员权限、待重启状态、磁盘空间和补丁。
2. 生成计划：Win7 RTM → 前置更新 KB2533552 + SP1；Win7 SP1 → 缺失补丁 + .NET 4.8；更高系统 → 安装 .NET 4.8；已装 4.8/4.8.1 但缺 2026-12 安全更新时 → 按系统版本补对应 KB（见下方兼容性表）。
3. 缺包时从微软官方地址下载；HTTPS 没下完整时再试一次 HTTP 直连，并按最小体积校验，半截文件会被删除。
4. 补丁走 `wusa`，SP1 与 .NET 走安装程序，识别 0 / 3010 / 2359302 / 5100 / 0x80240017 等退出码。
5. 需要重启时停止本轮并写入 RunOnce；重启登录后自动继续下一阶段。

## 代码结构

| 文件 | 职责 | 约束 |
| --- | --- | --- |
| domain.c | 系统名称、包目录、计划规则 | 纯函数，不碰注册表和文件 |
| probe.c | 系统与补丁探测 | 只读注册表和目录 |
| install.c | 包查找、进程调用、执行编排 | 唯一调用 `CreateProcessW` 的地方 |
| download.c | WinHTTP 下载 | 只写 `.downloading` 临时文件 |
| ui.c | 窗口与消息 | 工作线程只发消息，不直接碰控件 |
| support.c | 日志与 RunOnce | 失败不抛异常，静默降级 |

规则测试在 `netfx48-check.exe` 里，覆盖 Win7 RTM/SP1、Win8/8.1、Win10/11、2026-12 补丁映射、包元数据和下载地址。

## 构建

- 运行端：Windows 7 全版本到 Windows 11，需要管理员权限。
- 构建端两条路：Visual Studio 的「使用 C++ 的桌面开发」工作负载（生成 Win32 工程，推荐），或 32 位 mingw-w64（gcc + windres，无 VS 环境时使用）。
- mingw 放在 `%LOCALAPPDATA%\NetFx48Installer\mingw32\bin\gcc.exe`，或用 `-Gcc` 指定；不需要 .NET SDK。
- 产物：VS 输出 `build\vs\Win32\Release\NetFx48Installer.exe`，Release 构建后自动复制到 `deploy\`；mingw 输出 `build\native\NetFx48Installer.exe`，加 `-Deploy` 才复制。

Visual Studio 里打开 `NetFx48Installer.sln`，平台选 Win32、配置选 Release，生成即可（输出在 `build\vs\`）。命令行等价：

`msbuild NetFx48Installer.sln /p:Configuration=Release /p:Platform=Win32`

`verify.ps1` 会优先用 VS 的 MSBuild 构建，找不到 C++ 工具链时才回退到 mingw。

```powershell
powershell -ExecutionPolicy Bypass -File tools\build-native.ps1            # 构建
powershell -ExecutionPolicy Bypass -File tools\build-native.ps1 -Deploy    # 构建并复制到 deploy
powershell -ExecutionPolicy Bypass -File tools\build-native.ps1 -Preview   # 额外生成免管理员预览版
```

一键验证：

`powershell -ExecutionPolicy Bypass -File verify.ps1`

会用 VS（或 mingw）构建单文件、运行 45 项规则测试并检查交付产物。离线环境可用 `-SkipTests` 跳过测试。

## 测试

| 程序 | 覆盖 |
| --- | --- |
| netfx48-check.exe | 各系统版本的安装计划、步骤顺序、2026-12 补丁映射、包元数据与下载地址 |
| 规则测试 | 45 项，`verify.ps1` 自动执行 |

## 离线包

`deploy\packages` 中按系统架构准备：

| 文件 | 说明 |
| --- | --- |
| `windows6.1-KB2533552-<arch>.msu` | SP1 前置更新 |
| `windows6.1-KB976932-<arch>.exe` | Windows 7 SP1 |
| `windows6.1-KB4490628-<arch>.msu` | 服务堆栈更新 |
| `windows6.1-KB4474419-<arch>.msu` | SHA-2 代码签名支持 |
| `windows6.1-KB4019990-<arch>.msu` | d3dcompiler 更新 |
| `windows11.0-KB5137299-<arch>.msu` | 2026-12 更新：Win11 26H2 |
| `windows11.0-KB5137282-<arch>.msu` | 2026-12 更新：Win11 24H2/25H2、Server 2025 |
| `windows10.0-KB5137284-<arch>.msu` | 2026-12 更新：Server 2022（.NET 4.8.1） |
| `windows10.0-KB5137287-<arch>.msu` | 2026-12 更新：Server 2022（.NET 4.8） |
| `windows10.0-KB5137285-<arch>.msu` | 2026-12 更新：Win10 21H2/22H2（.NET 4.8.1） |
| `windows10.0-KB5137288-<arch>.msu` | 2026-12 更新：Win10 21H2/22H2（.NET 4.8） |
| `windows10.0-KB5137289-<arch>.msu` | 2026-12 更新：Win10 1809、Server 2019 |
| `windows10.0-KB5137295-<arch>.msu` | 2026-12 更新：Win10 1607、Server 2016 |
| `NDP48-x86-x64-AllOS-ENU.exe` | .NET 4.8 运行时（两种架构共用） |
| `ndp48-x86-x64-allos-chs.exe` | 中文语言包（可选） |

x86 与 x64 可同时存放，程序按系统架构选择。2026-12 的包名不必和上表完全一致，微软目录里的 `windows10.0-kb5137288-x64-ndp48_<哈希>.msu` 这类原始文件名只要含 KB 号和架构就能被识别。

### 用脚本下载补丁

`tools\fetch-patch.ps1` 从微软更新目录取文件，按 `-Kb`、`-Arch` 定位并保存到指定路径：

```powershell
powershell -ExecutionPolicy Bypass -File tools\fetch-patch.ps1 -Kb KB2533552 -Arch x64 -OutFile deploy\packages\windows6.1-KB2533552-x64.msu
powershell -ExecutionPolicy Bypass -File tools\fetch-patch.ps1 -Kb KB976932 -Arch x64 -Extension exe -OutFile deploy\packages\windows6.1-KB976932-x64.exe
powershell -ExecutionPolicy Bypass -File tools\fetch-patch.ps1 -Kb KB5137299 -Arch x64 -Product 'Windows 11' -OutFile deploy\packages\windows11.0-KB5137299-x64.msu
```

- 同一系统的另一架构把 `-Arch` 改成 `x86` 再跑一次；只放当前要装的架构也可以。
- 2026-12 的补丁用 `-Product` 按目录里的产品名筛选：Win11 写 `Windows 11`，Win10 写 `Windows 10`，Server 2019/2016 写 `Windows Server 2019`、`Windows Server 2016`；Server 2022 和 Server 2025 在目录里叫 `Microsoft server operating system version 21H2` 和 `... version 24H2`。
- .NET 4.8 运行时和中文语言包地址固定，直接从微软下载页取，文件名必须和上表一致。
- 也可以不放包，由程序在联网时自行下载。

## 兼容性与限制

- 单个 32 位 exe，64 位系统通过 WOW64 运行；不需要任何 .NET 版本，也不需要开启 .NET 3.5。
- 2026-12 .NET 安全更新（CVE-2026-142748，NemesIIS：IIS + ASP.NET 预认证远程代码执行）按系统补对应 KB：Win11 26H2 → KB5137299；Win11 24H2/25H2、Server 2025 → KB5137282；Server 2022 → KB5137287（4.8）或 KB5137284（4.8.1）；Win10 21H2 LTSC 2021/22H2 → KB5137288（4.8）或 KB5137285（4.8.1）；Win10 1809、Server 2019 → KB5137289；Win10 1607、Server 2016 → KB5137295。已装 4.8/4.8.1 但缺补丁的机器会在界面里多出一步补丁安装。
- Win7 SP1 / Win8.1 / Server 2012 R2 已停止支持，微软不再发布对应 .NET 更新，工具只负责装到 4.8。
- 补丁由 `wusa` 安装；返回 0x80240017（不适用）时，26H2 的 KB5137299 判失败并提示查看日志，其余系统按「已被更新的累积更新取代」处理。
- Windows 8（build 9200）本身不支持 .NET 4.8：界面会提示升级到 8.1，Server 2012 可以直接安装。
- 安装阶段微软安装器不提供百分比，界面只显示步骤和用时，不伪造进度。
- 重启后的自动续跑仍会弹一次管理员确认。
- exe 未签名，首次运行会显示「未知发布者」。
- 日志位于 `%TEMP%\NetFx48Installer.log`，界面上的「打开日志」直接打开该文件。

## 发布

改完代码、提交并推送后，一条命令构建、打标签、发版并校验附件：

```powershell
powershell -ExecutionPolicy Bypass -File tools\publish-release.ps1 -Version v1.0.1
```

- 先推送分支；工作区有未提交改动会拒绝执行。
- 默认用 `tools\release-notes-template.md` 作为发布说明，可用 `-NotesFile` 指定自己的 Markdown。
- `-Draft` 先存草稿，`-SkipBuild` 直接用现有 exe，`-DryRun` 只预览不发布。
- 凭据取本机已保存的 GitHub 登录信息，也可设置 `GITHUB_TOKEN`。
- 发布后会重新下载附件比对 SHA256，不一致直接报错。

## 许可证

Apache License 2.0，详见 `LICENSE`。
