# 食人路灯试玩

打开 `L_LampStreet`，从默认出生点开始。主路中央有一盏悬在路面上方的黄铜提灯，右侧窄巷能绕到灯后。没有新增按键。以下规则供开发和验收使用。

## 试玩路线

| 操作 | 应看到或听到的结果 |
| --- | --- |
| 沿路中央走到光圈边缘，灯变色后立刻按 S 退回 | 光线继续明暗起伏，伴随电流声。断电声响起，调查员仍能行动 |
| 在同一轮预警中多次跨过边缘 | 倒计时不变。熄灯时只结算一次，结果取决于当时所在的位置 |
| 灯重新亮起后，从中心线按住 W 步行穿过 | 默认步速来不及通过。熄灯时动作立即停止，画面变黑。约 1.1 秒后同一控制器接管出生点的新调查员，体力已满 |
| 松开按键，等体力充足后按住左 Shift 和 W 直穿 | 预警仍会出现。及时跑出的人可以继续行动，回头可见灯重新亮起 |
| 灭灯后走进圈内，再于复亮前离开 | 黑暗期间不会触发。复亮时还在灯下会开始一轮新的完整预警 |
| 从右侧小巷绕行 | 路灯保持正常亮度 |

碰撞体刚触到边缘时不算进入。判定使用调查员胶囊中心在地面上的投影，正好处在边界计入圈内。灯光亮度、镜头、骨骼和渲染质量不会改变判定。当前只结算由玩家控制的调查员。

## 在编辑器里跟踪一次吞噬

先打开 `Content/TheUnwrittenRules/Anomalies/StreetLamp` 下的 `AI/BT_FeedingLamp` 和 `Abilities/GA_FeedingLamp`。启动 PIE 后，在行为树的调试筛选器里选中对应路灯的 AI 实例，观察执行高亮和右侧黑板。想逐步检查命中判定，可在能力蓝图的事件图表中给 `Snapshot Light Pool` 和 `Consume Investigator` 加断点。退回圈外时只应命中前一个断点。

| 资源 | 执行逻辑 |
| --- | --- |
| `../Shared/BP_AnomalyPawn` | 固定型怪异父蓝图。通过 `Configure Anomaly` 把子蓝图的配置交给共享组件，授予能力并应用初始效果 |
| `../Shared/AIC_Anomaly` | `Start Anomaly Behavior` 接收配置的树并调用 `Run Behavior Tree`。每盏灯拥有独立的黑板和能力组件 |
| `Blueprints/BP_FeedingLamp` | 构造脚本为 `LampRule` 连接灯具和感知范围。感知或阶段发生变化时，`On Reading Changed` 依次写入目标、熄灯时长和阶段 |
| `AI/BB_FeedingLamp` | `Investigator` 用于唤醒行为树，`BlackoutSeconds` 指定等待时长，`Phase` 记录常亮、预警或熄灯 |
| `AI/BT_FeedingLamp` | 从左到右优先处理熄灯恢复、预警等待、启动吞噬和常亮待机。黑板变化时装饰器中断相应分支 |
| `AI/Tasks/BTT_StartFeeding` | 再检查一次灯下是否有人，避免使用上一帧的目标。从本灯已授予的能力中查找吞噬能力，通过 `Try Activate Ability by Class` 启动它，列表中的位置可以改变 |
| `Abilities/GA_FeedingLamp` | 提交能力，启动预警并等待。到期时重新采集圈内人员，校验轮次，断电并逐个结算。失效时取消能力 |
| `AI/Tasks/BTT_Relight` | 行为树等待熄灯时长后，向本灯发送 `Event.Anomaly.FeedingLamp.Relight`。能力接收一次事件并结束。正常结束和取消都经过 `OnEndAbility` 恢复灯光 |

C++ 负责光圈几何检查、灯光与声音输出、能力授予和死亡重生接口。常亮待机和预警等待使用原生任务 `Wait for Blackboard Change`，由黑板装饰器唤醒。`LampRule` 组件的 Tick 只更新感知与预警灯光，启动攻击的节点在行为树任务蓝图中。

## 蓝图调整

以下资源路径从 `Content/TheUnwrittenRules` 开始。

- `Core/Framework/BP_UWGameMode` 在开局时为每个带 `UW.Lamp` 标签的 Target Point 生成一盏灯。移动标记可改变灯位，保持标记竖直，原点落在光圈中心的地面上。使用标记时无需在相同位置额外放置灯蓝图。重生等待时间在 `Restart Delay`。
- 打开 `Anomalies/StreetLamp/Blueprints/BP_FeedingLamp`，在 **Class Defaults → Anomaly → Anomaly Definition** 中打开 `Anomalies/StreetLamp/Data/DA_FeedingLamp`，展开 `Initial Abilities`。路灯默认授予 1 级 `GA_FeedingLamp`，由 `BT_FeedingLamp` 决定何时启动，保持 `Activate on Spawn` 关闭。`Initial Effects` 默认留空。增加其他能力或效果见[怪异配置说明](../Architecture/AnomalyBases.md)。
- 在路灯的组件列表选中 `LampRule`，这里管理光圈、灯光和声音。`Radius` 默认 300 厘米。修改半径会同时调整灯光锥角和规则范围。`Warning Spill Candelas` 调整附近石墙上的预警反光。
- `Anomalies/StreetLamp/Abilities/GA_FeedingLamp` 的类默认值中，`Warning Seconds` 控制能力预警，默认 1.8 秒。`Blackout Seconds` 供行为树等待，默认 2.4 秒。每盏灯只允许一轮能力在运行，结束或取消会清除延时任务。
- 在 PIE 的世界大纲里选择 `BP_FeedingLamp`，再选择 `LampRule` 组件，查看 `Phase`、`Cycle Number`。可绑定 `On Phase Changed` 和 `On Investigator Consumed` 响应表现。调查员的移动、全身动画与体力继续使用原设置。

灯具源件在 `ArtSource/Sculta`，单位为厘米。Sculta 源文件导出时包含全部部件，FBX 转换后立柱朝 UE 的 +Y 方向。玻璃发光使用自定义图元数据第 0 至 3 项。两个单声道电气音效保存在 `ArtSource/Audio`。

## 自动化回归

在编辑器自动化测试中运行 `TheUnwrittenRules.Anomalies.FeedingLamp`。测试在临时世界检查图表、标记生成、光圈边界、反复进出、取消、复亮、即死与重生，不保存关卡。它还会停掉行为树，确认黑板仍能感知玩家且不会启动吞噬，再让两盏灯错时触发，检查复亮信号和取消操作是否相互独立。
