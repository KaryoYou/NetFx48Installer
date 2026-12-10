# 修复规格: NetFx48Installer.bat 检测可靠性

## 背景

`NetFx48Installer.bat` v2 用于在装 .NET Framework 4.8 之前判断系统是否支持、是否已装、缺哪些前置补丁。
实际运行发现它会给出错误结论，最严重的是「已装 4.8 却报未安装」，以及 Win7 分支直接抛批处理错误。

## 问题现象

1. 本机（Windows 11 build 26300，注册表 Release=534296 即 4.8.1）运行 `/q` 输出 `NETREL=0`，脚本认为未安装 4.x。
2. Windows 7 / Server 2008 R2 分支执行时，控制台出现 `The system cannot find the batch label specified - CheckPatchable`，`PATCHABLE` 永远为空。
3. 脚本检测了「待重启」和「磁盘剩余空间」，但报告里从不显示，用户按建议安装仍可能失败。
4. 新系统（Windows 11 24H2 起）已移除 `wmic`，依赖它的磁盘空间与补丁查询静默失败。
5. 补丁兜底用 `if exist "目录*KB*"` 判断，实测该写法恒为假（目录内 640 个 KB 包仍判不存在）。
6. `chcp 936` 改变控制台码页后不恢复，脚本退出后同窗口其它命令可能乱码。
7. Windows Server 2025（build 26100）会被显示为 Windows 11，系统名称失真。
8. 机器没有 Windows 更新待重启，但报告显示「待重启：是」；实际是第三方软件写入的文件替换挂起项。

## 根因

| 编号 | 根因 | 位置 |
| --- | --- | --- |
| R1 | `for /f "tokens=1,2,"` 只声明两列，却读取 `%%C`，Release 值永远读不到 | `:GetNetInfo` |
| R2 | 调用了未定义的 `:CheckPatchable` 标签 | `:Chk_Win7RTM`、`:Chk_Win7SP1` |
| R3 | `PENDING`、`FREEB`、`FREEMB` 计算后未进入报告；`BLOCK` 从未赋值 | `:CheckEnv`、`:Finish` |
| R4 | 只调用 `wmic`，无 PowerShell / 注册表兜底 | `:CheckEnv`、`:CheckKBs` |
| R5 | `if exist` 不支持文件名中段的通配符匹配 | `:CheckKBs` |
| R6 | 切换码页前未保存原值，退出路径未恢复 | 全局 |
| R7 | build 号映射表按「>=22000 即 Windows 11」硬编码，未区分 Server | `:GetOSInfo` |
| R8 | 把 `PendingFileRenameOperations` 等同于系统更新待重启，第三方软件写入即误报 | `:CheckEnv` |

## 修复方式

1. 版本读取改为取第 3 列，并优先 64 位注册表视图、失败回落默认视图；区分「读取失败」与「未安装」。
2. 补齐 `:CheckPatchable`，把管理员权限、待重启、磁盘空间汇总为可安装性与阻塞项。
3. 待重启与系统盘剩余空间进入详细报告和机读输出，并在建议中提示先重启。
4. 磁盘空间改为 PowerShell `Get-PSDrive` 优先、`wmic` 字符串截取兜底；补丁检测改为 `wmic` 流式匹配 + CBS 注册表 + `dir /b` 三重兜底，避免拼长字符串。
5. 保存并恢复控制台码页；日志目录不可写时退回脚本所在目录。
6. 补全 Windows 10/11/Server 的 build 映射，Server 单独命名。
7. 统一用延迟展开读取运行时变量，并对 build 号做数字校验，避免非数字导致 `if` 语法错误。
8. 清理未使用变量与死分支，头部注释补充退出码语义。
9. 待重启只认 CBS `RebootPending` 与 Windows Update `RebootRequired`；`PendingFileRenameOperations` 拆为独立的「挂起文件操作」提示，不参与阻塞判断。

## 验收

- 在已装 4.8/4.8.1 的机器上，`/q` 输出 `RESULT=INSTALLED` 且 `NETREL` 等于注册表真实值。
- Win7 RTM/SP1 分支不再出现「找不到批处理标签」错误，`PATCHABLE`、`BLOCK` 有明确取值。
- 详细报告包含「待重启」「系统盘剩余」两行，待重启为是时建议里出现先重启提示。
- 缺少 `wmic` 时磁盘空间与补丁检测仍有可用兜底，不产生命令不存在报错。
- 脚本退出后控制台码页与运行前一致。
- build 26100 且为 Server 时显示 Windows Server 2025，Client 时显示 Windows 11 24H2。
- 两个脚本副本内容保持一致或以副本作为 v2 备份保留。
- 只有第三方文件替换挂起、没有系统更新重启标记时，「待重启」显示否。

## 验证

- [x] 修复前复现：`NetFx48Installer.bat /q` 输出 `NETREL=0`（本机实为 534296）
- [x] 修复前复现：缺失标签调用返回 errorlevel=1 并打印错误
- [x] 修复前复现：`if exist "...\Packages*KB*"` 在含 640 个 KB 包的目录上判为不存在
- [x] 修复后 `/q` 与详细模式在本机通过
- [x] 语法静态检查通过（`cmd /c` 全路径执行无报错）
- [x] Win7 分支模拟通过（无缺失标签错误，可安装性/阻塞项有输出）
- [x] 待重启判定验证：第三方挂起项不再触发「待重启」，真实 CBS 标记仍可识别
