# 功能规格: 分层引擎与纯 C# 安装

## 背景

原实现由批处理承担检测与安装，界面通过解析日志推断进度，逻辑分散在两处。按 Comfort 的分层做法重构后，安装逻辑全部进入 C#，批处理只作为旧环境兜底。

## 目标结构

- Client：NetFx48Installer.Gui（WinForms，.NET 2.0）
- Core：NetFx48Installer.Domain（模型、计划、包目录）
- Engine：NetFx48Installer.Application（用例、端口）、NetFx48Installer.Infrastructure（注册表、下载、进程、续跑、日志）
- Tests：Domain / Application / Architecture（net48 + xunit）
- deploy：exe、依赖 dll、packages、旧版批处理

## 分层约束

| 层 | 允许依赖 |
| --- | --- |
| Domain | 仅 BCL 基础类型，不引用外层与框架组件 |
| Application | Domain |
| Infrastructure | Application、Domain |
| Gui | Application、Domain、Infrastructure（仅启动时组装） |

架构测试验证：

- Domain 不引用 Application / Infrastructure / Gui / WinForms / Data。
- Application 不引用 Infrastructure / Gui。
- Infrastructure 不引用 Gui。
- Infrastructure 实现全部出站端口；Gui 不实现出站端口。
- Core 与 Application 源码中不出现进程和注册表调用。

## 安装流程

1. RegistrySystemProbe 读取系统版本、架构、.NET Release、管理员、待重启、磁盘和补丁状态。
2. DeployPlanBuilder 按版本生成步骤：RTM → KB2533552 + SP1；SP1 → 缺失补丁 + 4.8；其它 → 4.8。
3. DeployService 逐步骤执行：本地包优先，缺包走 WebDownloadClient（HTTPS → HTTP，最小体积校验）。
4. InstallerRunner 调用 wusa 或安装程序，映射退出码 0 / 3010 / 2359302 / 5100 / 2149842967。
5. 非 .NET 步骤要求重启时返回 RebootRequired；.NET 步骤要求重启时按安装完成处理。
6. RunOnceResumeStore 负责重启续跑，最多 5 次。

## 验收

- 解决方案按 Client / Core / Engine / Tests / Solution Items 分组，与磁盘目录一致。
- 不安装 2.0 目标包也能用 `dotnet msbuild` 生成。
- 生成后 `deploy` 目录包含 exe 与三个依赖 dll。
- 24 项测试通过：Domain 11、Application 7、Architecture 6。
- 界面原有行为不变：检测、步骤、下载进度、重启提示与自动续跑。

## 验证记录

- `dotnet msbuild NetFx48Installer.sln -p:Configuration=Release` 构建成功，产物进入 `deploy`。
- `dotnet test NetFx48Installer.sln -c Release` 全部通过。
- 架构测试能在加入反向依赖时失败（规则为程序集引用与源码扫描）。
- 未覆盖：真实 Win7 上的 C# 下载与安装链路，需要用 deploy 目录做实机回归。

## 已知取舍

- 旧批处理保留在 deploy 下，仅作兜底，不再同步维护。
- products 中的 net20 工程无法被 xunit 直接执行，测试工程用 net48 引用其产物。
- 安装阶段仍无法获得真实百分比。
