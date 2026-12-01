# 第二超频离线存档清理

[English](README.en.md)

游戏或 ModHub 无法打开时，可用此工具生成一份清理后的存档副本。解压整个工具目录即可使用。工具使用 Windows 自带的 PowerShell 5.1，在本机运行，无需启动游戏、安装 Node.js、安装 Unreal Engine 或上传存档。

## 操作步骤

1. 退出游戏后双击 `Clean-SecondOverclockSave.cmd`。它会从 Steam 安装资料找到玩家存档，按最后修改时间列出路径和时间。只查游戏存档目录顶层的玩家槽位，略过备份、Mod 记录和 Steam 云端目录。
2. 按 Enter 预览最新修改的一份，也可输编号切换槽位，或输入、拖入指定的 `.sav`。未找到 Steam 存档时可直接提供路径。请核对预览显示的路径和槽位。
3. 确认后输入 `WRITE`，工具会把带日期的新副本写入 `%LOCALAPPDATA%\SecondOverclock-Recovery`。输入 `WRITE AS` 可自选一个尚不存在的 `.sav` 路径，按 Enter 则结束预览。显示 `Cleaned copy written and verified` 后可按窗口中的路径找到新文件。
4. 如需使用新副本，先备份整个存档目录，并通过订阅或加载器停用或卸载**第二超频**，避免它重新写入融合条目。确认游戏已退出、云同步暂停，随后自行将清理副本按原文件名放回对应槽位，并保留原件和首次安装备份。如果仍无法打开游戏，请从同一槽位最近一份确认正常的备份恢复。

可在 PowerShell 中直接预览或输出新副本。

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Clean-SecondOverclockSave.ps1 -InputPath "C:\DRG-Recovery\slot-copy.sav"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Clean-SecondOverclockSave.ps1 -InputPath "C:\DRG-Recovery\slot-copy.sav" -Apply -OutputPath "C:\DRG-Recovery\slot-cleaned.sav"
```

## 支持范围

- 支持已核对的 Windows 玩家存档格式（UE 4.27.2、GVAS v2、FSD v2，存档头 changelist 为 `148500`、`150580` 或 `158958`）。清理清单包含 453 组已发布融合身份与已下架的 300。
- 从购买记录、已拥有与已锻造图纸中移除清单内的相应 GUID，清空命中的待领取奖励，并清理普通、角色与随机预设中的命中装备引用。未命中的记录原样保留，清理不会退还资源或补填原版超频。
- 写入范围限于新副本。Mod 的事务日志、首次备份、设置和云端记录由玩家保留。文件格式未知、已损坏、发现已知冲突，或识别到的 Mod GUID 出现在无法安全处理的位置时，工具会停止。
- 原版资产和 Mod 共用同一个 GUID 时，单凭存档无法可靠判断归属。工具会拒绝处理清单中已知的冲突。其他 Mod 或新版本仍可能引入未识别的重合。若怀疑发生这种情况，请恢复同一槽位最近一份确认正常的备份。看到“未找到支持的第二超频引用”时，也只能确认清单覆盖的字段与身份。

## 清单维护

维护者运行 `node Scripts/Build-DOROfflineCleanupIds.mjs --check`，核对清单与登记读回、准入和历史身份。当前 908 个 GUID 与 160 个维护中的原版武器超频 GUID 无交集，在原版基础 PAK（SHA-256 `3e550c7b48906cc8aaf111b814af5747b128d04daac051644de903c82bce2679`）解出的 105,847 个资源成员中也未找到相同的 16 字节值。本检查覆盖这一份原版资产输入，另有原版已知 GUID 的命中对照。新增已核实的重合须列为 `protected`。

支持新游戏版本前，核对该版本全部生效原版资产与清理清单的精确 GUID 重合，再用该版本的槽位副本核对标签布局、清理结果和保留数据。符合这些条件后更新 `SaveCleanup.cs` 的 changelist 许可范围。若原版与融合身份重合，先在生成脚本中保护对应 GUID。
