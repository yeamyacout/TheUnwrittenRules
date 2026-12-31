# 无眼巡夜人的更新频率和压力测试

## 调整入口

在 `DA_Watchman` 的「移动怪异 → 性能」中设置。UE 的 Significance Manager 每 0.2 秒根据本地视点和最近渲染情况更新一次评分。Animation Budget Allocator 只接管移动怪异的网格，调查员继续使用原来的动画蓝图和双网格。

| 情况 | 目标记忆与门检测 | 骨骼处理 |
| --- | --- | --- |
| 玩家附近、调查、落点静听、警告或追猎 | 按蓝图服务节奏，默认 0.1 秒 | 保持全速，保留落脚、警告与挥棍通知 |
| 超出近处范围，仍在 50 米内或最近被渲染 | 中距离巡逻刷新间隔，默认 0.3 秒 | 动画预算器按负载调度，离屏时仍处理蒙太奇 |
| 超过 50 米且最近没有被渲染 | 远距离巡逻刷新间隔，默认 1 秒 | 预算优先级更低，离屏普通巡逻可跳过骨骼刷新 |

- 默认全速距离为 20 米，无眼还会保护脚步衰减的最远距离并预留 2 米。当前脚步约 24 米，所以实际约 26 米内始终全速。视点背对巡夜人也有效。
- `BTS_WatchmanRefresh` 的间隔保持不变。中远距离只错开普通巡逻和待机的重复工作。`Hear`、`FinishAction`、接触和静听回调仍即时处理。行为树、移动、听觉、回声和复活保持运行。
- 见[门的通行和异步绕行](Doors.md)。固定怪异不会加入移动怪异评分。固定怪异的控制器如果没有蓝图 Tick 逻辑就关闭自身逐帧转向。行为树组件和碰撞事件继续工作。

## 复测方法

在已编译 Editor 的工程目录下，用 PowerShell 指定本机 UE 安装路径。以下命令只使用临时世界，不会保存关卡。

```powershell
$Editor = 'D:/software/ue/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe'
$Project = (Resolve-Path 'TheUnwrittenRules.uproject').Path
$Trace = Join-Path $PWD ('Saved/Watchman-' + (Get-Date -Format 'yyyyMMdd-HHmmss') + '.utrace')
& $Editor $Project -unattended -nosound -nop4 -nullrhi -nosplash -NoSaveConfig -NoLoadStartupPackages -UWWatchmanScale -UWScaleRepeats=3 -UWScaleFrames=240 '-trace=cpu,frame,bookmark' "-tracefile=$Trace" '-ExecCmds=Automation RunTests TheUnwrittenRules.Performance.WatchmanScale; Quit' '-TestExit=Automation Test Queue Empty'
```

在日志中查找 `UW_SCALE scene=` 和 `UW_SCALE_TRANSITIONS`。在 Unreal Insights 中查看 `UW_WatchmanScaleWorldTick`、`UW_UpdateAnomalySignificance` 和 `UW_WatchmanServiceWork`。不带 `-UWWatchmanScale` 时，普通回归自动跳过压力场景。

每组 1、10、30、50 只无眼，分别测近处巡逻、远处背向巡逻和向同一扇锁门移动。固定步长 1/60 秒，先预热 60 帧，随后统计 240 帧的世界更新耗时、活跃行为树数、位移和骨骼变换版本变化率。近远切换检查在计时窗口之外执行。

## 本机实测

下表为 50 只无眼时每组三轮的中位数，单位为毫秒。P50 表示典型帧，P95 表示约 95% 的帧不超过该耗时。两次优化后采样保留在表中，便于比较波动。

| 场景 | 原始 P50 / P95 | 优化后第一组 P50 / P95 | 优化后第二组 P50 / P95 |
| --- | --- | --- | --- |
| 近处巡逻 | 1.183 / 1.503 | 1.190 / 1.516 | 1.167 / 1.476 |
| 远处背向 | 1.143 / 1.455 | 0.780 / 1.030 | 0.762 / 0.910 |
| 集中到锁门 | 1.382 / 1.829 | 1.420 / 1.981 | 1.361 / 1.759 |

远处巡逻的 P50 降低约 32% 至 33%。近处和锁门组有波动，尚未看到稳定提速。远处场景中 50 个行为树保持运行，平均位移保持 480 厘米。复测同一实例，靠近后 24 帧中骨骼刷新 24 次，远离后 24 帧中刷新 0 次。关键活动的开启和解除都同步切换了更新策略。

NullRHI 测量的是临时世界的 CPU 更新时间。它无法验证实际可见性、GPU、声音混合和整机帧率。进图后可在可听范围内背向无眼，确认脚步连续，再观察远近切换、近身挥棍和多人被门阻挡时的表现。
