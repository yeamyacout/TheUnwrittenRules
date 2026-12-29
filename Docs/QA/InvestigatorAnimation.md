# 调查员全身运动匹配

## 在关卡里检查

用 UE 5.8 打开 `/Game/TheUnwrittenRules/Maps/FirstDistrict/L_LampStreet`，从默认出生点开始游戏。输入由 `BP_UWPlayerController` 处理，移动速度、体力与声音在 `Player/Data/DA_Investigator` 配置。

| 操作 | 观察点 |
| --- | --- |
| 低头，按 W 起步后松开 | 能看到身体、脚和摆臂，起步、稳定行走和停步的姿势不同 |
| 按住 W 和左 Shift，快速从 W 换到 S | 冲刺反向经过变向动作，角色仍由 CharacterMovement 控制 |
| 持续在空地跑到体力耗尽 | 即使保持按键，人物也会回到行走。体力恢复后可再次跑动 |
| 按住左 Ctrl，前后、左右移动，再松开 | 蹲行有独立动作，站起前会检查头顶空间 |
| 站立或蹲伏时原地转动视角 | 双脚跟随朝向调整，镜头不绑定头骨旋转 |
| 面向出生点左前方的低栏，在一步内按空格 | 双手撑栏，过栏后可接走或跑。空地、高墙、支撑不足或落点被挡时不能起跨 |

## 脚步和声音

低头向前走两秒，切换到冲刺，再松开移动键。每次落脚应只有一声，普通走步轻于冲刺。碰到墙停止移动后不应持续响。分别在 30、60、120 帧观察。用 `TheUnwrittenRules.Player.MovementNoise` 检查动画落脚、实际传播的间隔、停步以及巡夜人从警告转为追猎的过程。声卡、蓝牙和设备缓冲引入的延迟仍需实际试听。

在本机 `LocalGASP/MotionMatching/Clips` 里打开步行动画，查看 `Footsteps` 轨道。左右脚的 `Footstep L` 和 `Footstep R` 可在时间轴上拖动。新片段也可手动添加 `Investigator Footstep`，勾选 `Right Foot` 表示右脚。

`BP_Investigator` 的世界网格把通知传给 `Footsteps` 组件。第一人称网格只复制姿势。组件使用当前步态和 `DA_Investigator` 选择声音，将对应脚踝的位置投影到地面后上报听觉事件。蹲行保持静音，翻越完成和重落地沿用各自的事件。

| DA_Investigator 设置 | 本地音量 | AI 响度 | 传播上限 |
| --- | ---: | ---: | ---: |
| Walk Sound | 0.40 | 0.20 | 6 米 |
| Sprint Sound | 0.76 | 0.80 | 32 米 |
| Crouch Sound | 0 | 0.05 | 2 米 |

走路与冲刺各有 6 个片段，连续两步避开同一录音。资产在 `Player/Audio`，使用 48 kHz 单声道 PCM 并设为 Force Inline。原始剪辑位于 `ArtSource/Audio`。每组都可以在数据资产中替换。初始版本的两组实录经单步切分、均衡、动态调整、轻微早期反射和起音裁切。冲刺另叠加鞋底摩擦细节。

- 石路步行取自 [Fission9 的 Hiking Boot Footsteps on Stone](https://freesound.org/people/Fission9/sounds/521590/)，[CC0](https://creativecommons.org/publicdomain/zero/1.0/)。
- 靴子跑步取自 [sturmankin 的 concrete_17c_boots_run.wav](https://freesound.org/people/sturmankin/sounds/272301/)，[CC0](https://creativecommons.org/publicdomain/zero/1.0/)。

## 动画蓝图和调试

下列路径从内容浏览器的 `Content/TheUnwrittenRules` 开始。

- `Player/Blueprints/BP_Investigator` 的 Mesh 使用 Manny 和 `Player/Animations/ABP_Investigator`。CharacterMovement 负责行走、蹲伏和重力。冲刺请求与体力判断共用一套条件。
- FirstPersonMesh 的 `ABP_InvestigatorView` 通过 Copy Pose From Mesh 跟随世界身体，再应用第一人称模板的 Control Rig。蹲伏与翻越时会减弱站姿修正。只有本机视图隐藏头部。
- 在 PIE 期间打开 `ABP_Investigator`，将调试对象选为当前人物的动画实例。看 `Matching Active`、`Motion Query`、`Search Database` 和 `Matched Pose`。展开最后一项可读到引擎实际选择的动画、时间、播放速率、搜索代价和数据库。翻越完全覆盖下肢时，匹配结果暂时清空。
- 类默认值中的 `Investigator / Motion Matching` 可替换 Chooser，调整预测、转身和变向角度、落地速度阈值与走跑、蹲行的播放速率范围。展开 `Transition Windows` 可以按秒调整每类过渡的选库时长。移动速度在 `Player/Data/DA_Investigator` 的 Movement 分组中调整。
- 本地表 `Player/Animations/LocalGASP/MotionMatching/CHT_Investigator` 用步态、动作阶段、是否蹲伏筛选候选库。可从结果列打开对应的 Pose Search Database。具体从哪一帧开始播放由 Motion Matching 节点决定。

## 数据流

1. 动画实例读取 CharacterMovement 的当前速度、加速度、制动参数和朝向。轨迹按 0.04 秒间隔记录 12 个历史样本，按 0.1 秒间隔预测 8 个样本。瞬移和进出翻越时重新初始化轨迹。
2. 根据调查员现有的动作选用 GASP Dense 数据。站立、蹲伏有各自的待机、转身、起步、循环、变向和停步。现有冲刺速度 470 厘米/秒对应样例的 Run。下落、轻重落地和翻越后移动另有分库。空格仍用于翻越。
3. Motion Matching 在候选库内比较轨迹和骨盆、双脚等历史姿势，用 Blend Stack 过渡。Offset Root Bone 缓冲转身，Foot Placement 和 Leg IK 校正双脚。根轨迹进入索引，播放时锁定到参考姿势，避免角色重复位移。
4. 翻越沿碰撞检测过的路径推进。已有的手部支撑和视点曲线保持生效，离手后使用 Motion Warping 的 Skew Warp 将身体弧线对准实际落点。可在人物蓝图中调节 Vault Look Down。
5. `Motion Set` 和 `Motion Chooser` 分别指定本机翻越数据和运动匹配选择表。步行、冲刺和蹲伏只走 Motion Matching。缺少资产时请查看输出日志并补齐本机数据，索引生成期间等待完成。缺少翻越曲线时禁用翻越。

## 在本机生成 GASP 数据

从 [Fab](https://www.fab.com/listings/880e319a-a59e-4ed2-b268-b32dac7fa016) 获取 UE 5.8 的 Game Animation Sample。编译工程的 Editor 目标，关闭编辑器后在工程根目录执行下面的 PowerShell 命令。按本机安装位置修改两个路径。

```powershell
$editor = "D:\software\ue\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$sample = "D:\UE_project\GameAnimationSample"
& $editor "$PWD\TheUnwrittenRules.uproject" -run=UWImportGasp "-GaspProject=$sample" -nullrhi -unattended -nop4 -nosound -NoLiveCoding -NoSaveConfig -culture=en
```

导入器只读挂载样例角色目录，用样例 IK 重定向器生成 Manny 动画，保留搜索排除区间、切入限制和代价标记。它复用已有的 27 段原地动作及翻越曲线，首次安装时也会生成这套资源。完成数据库索引校验后才保存 Chooser。使用本次 UE 5.8 样例，运动匹配部分共生成 659 段独立动作、4 个 Schema、25 个库和 59,459 个可搜索姿势。不同版本的源样例可能改变数量。

已安装时命令保留本机文件。若需从头重建，请关闭 UE，把 `Content/TheUnwrittenRules/Player/Animations/LocalGASP` 移到工程外备份，再运行命令。Git 忽略此目录。公开仓库只提交工程蓝图、代码和导入工具，本机的 Fab 样例及重定向源资源保留在本地。参见 [Fab 标准许可](https://www.fab.com/eula) 和 [UE 模板示例许可第 5 条](https://www.unrealengine.com/eula/unreal)。

新导入的移动片段会自动生成落脚通知。已有的本机动作库可在关闭编辑器后运行下列命令补齐。它只扫描本机重定向的片段，跳过已有调查员落脚通知的片段，以保留手工调整。

```powershell
& $editor "$PWD\TheUnwrittenRules.uproject" -run=UWImportGasp -FootstepsOnly -nullrhi -unattended -nop4 -nosound -NoLiveCoding -NoSaveConfig
```

需要重新定位已有通知时，在上述命令中追加 `-ReplaceFootsteps`。它会替换调查员的落脚标记，手工调整的时间也会被覆盖。其他通知和搜索区间保留。

## 自动检查

运行 `TheUnwrittenRules.Player.MovementNoise` 检查实际落脚通知、第一人称脚部姿势、步频、AI 听觉、翻越和落地。下面的命令会另外启用 UE 离线音频设备，逐帧检查走跑音效进入播放队列时，第一人称同侧脚是否已进入接地区间。这个检查无法测量耳机或扬声器的输出延迟。

```powershell
& $editor "$PWD\TheUnwrittenRules.uproject" -DeterministicAudio -NoAudioThread -nullrhi -unattended -nop4 -NoSaveConfig -NoLoadStartupPackages "-ExecCmds=Automation RunTests TheUnwrittenRules.Player.MovementNoise; Quit" "-TestExit=Automation Test Queue Empty"
```

在编辑器的自动化测试中运行 `TheUnwrittenRules.Player.Animation` 和 `TheUnwrittenRules.Player.MotionMatching`。前者检查身体、视图、本机动作集和过栏曲线。后者检查匹配节点、姿势历史、左右脚目标和 IK。运行前需要安装本地数据，还会检查 Chooser 结果、索引覆盖、特征数值、根骨锁定和前向循环的索引速度。
