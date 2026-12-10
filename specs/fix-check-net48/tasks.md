# 任务清单: NetFx48Installer.bat

- [x] T1 复现并确认 R1~R7 根因（含注册表、缺失标签、通配符、wmic 实测）
- [x] T2 重写版本读取与 NETNAME/ NET48 判定，区分读取失败
- [x] T3 补齐 :CheckPatchable，输出可安装性与阻塞项
- [x] T4 待重启、磁盘空间进入报告；磁盘改用 PowerShell 优先
- [x] T5 补丁检测改三重兜底，移除 `if exist` 通配符写法
- [x] T6 码页保存/恢复、日志目录兜底
- [x] T7 补全 build 映射与 Server 命名，增加 build 数字校验
- [x] T8 清理死变量/死分支，更新头部注释与退出码说明
- [x] T9 本机 `/q` 与详细模式验证，对照验收项逐条勾选
- [x] T10 待重启判定拆分：仅认 CBS/WU 重启标记，文件替换挂起单独提示

## 验证记录

- 本机 `/q`：`RESULT=INSTALLED;BUILD=26300;ARCH=x64;NETREL=534296;RC=0;PENDING=1;FREEGB=281`
- 详细模式：报告含待重启、系统盘剩余两行，中文无乱码
- 码页：从 65001 启动，退出后仍为 65001
- Win7 分支模拟（build 7601、NET48=0、FREEGB=1）：无缺失标签错误，输出 NEED_PATCH、阻塞项与补丁可行性，退出码 1
- 无 wmic 环境：磁盘与补丁检测走 PowerShell/注册表兜底，无命令不存在报错
- 本机（仅 aTrust 写入 PendingFileRenameOperations）：`PENDING=0;PENDINGFILE=1`，报告「待重启：否」
- 模拟 CBS RebootPending 存在：报告「待重启：是」，阻塞项与结论提示均生效
