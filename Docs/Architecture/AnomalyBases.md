# 用蓝图创建怪异

在内容浏览器打开 `Content/TheUnwrittenRules/Anomalies/Shared`。右键父蓝图，选择 **Create Child Blueprint Class**，把子蓝图保存在对应怪异的目录里。

| 父蓝图 | 适合的怪异 | 内置组件 |
| --- | --- | --- |
| `BP_AnomalyPawn` | 固定在原地的路灯、钟、镜子 | 场景根组件，按需添加模型与传感器 |
| `BP_AnomalyCharacter` | 需要行走、巡逻、追赶的怪异 | 胶囊、骨骼网格体组件、Character Movement |

两类父蓝图都继承了能力系统、怪异属性集和 `Anomaly Component`。共享控制器为 `AIC_Anomaly`。父蓝图默认没有能力、效果和行为树。移动型需要在子蓝图中指定模型和动画，使用寻路时还需要关卡提供导航数据。

## 选择和编辑数据资产

1. 在怪异的 `Data` 目录创建 **Data Asset**，选择 **Anomaly Definition**（`UWAnomalyDefinition`），命名为 `DA_怪异名`。
2. 打开怪异子蓝图，在 **Class Defaults → Anomaly → Anomaly Definition** 选择该资产。关卡中的单个实例也可以改用另一份定义。
3. 双击数据资产，在 **Anomaly** 下编辑以下字段并保存。修改会影响所有引用它的新实例，已生成的怪异不会重复初始化。

| 字段 | 使用方法 |
| --- | --- |
| `Anomaly Id` | 填写稳定的怪异类型名。同类实例可以共享名称 |
| `Anomaly Level` | 设置初始等级，最低为 1。效果可以修改 GAS 属性 `AnomalyLevel`，用组件的 `Get Anomaly Level` 读取当前值 |
| `Disposition` | 可选 `Anomaly.Disposition` 下的 `Helpful`、`Neutral` 或 `Hostile`，供能力和行为判断使用 |
| `Counter Kill` | 默认开启。作为高等级目标时保护整批目标并反杀攻击者。关闭后只保护，不反杀 |
| `Indestructible` | 默认关闭。开启后不会死于怪异冲突。这个开关只保护自身，不影响等级判定 |
| `Initial Abilities` | 点 **+**，在每行选择一个 Gameplay Ability 类。展开行设置 `Level`，勾选 `Activate on Spawn` 可在初始化时尝试激活一次 |
| `Initial Effects` | 点 **+** 选择 Gameplay Effect 类，展开设置 `Level`。效果依次施加给自己，持续时间、叠加和生效条件由效果资产决定 |
| `Behavior Tree` | 选择一棵主行为树，控制器使用树上指定的黑板。留空即可只运行 GAS |

能力等级、效果等级和怪异等级分别配置。裁决使用 ASC 当前生效的 Anomaly Level，包括 GE 修改的数值。立场影响行为选择，不提供免疫。GA 和 GE 的等级不会参与裁决。

## 在怪异能力蓝图中结算冲突

1. 从 `UWAnomalyGameplayAbility` 创建能力蓝图。用行为树决定何时尝试激活，在能力内实现杀人规律。仅仅接触或进入预警范围不会结算。
2. 在规律成立的时刻收集所有目标。用 `Is Valid Anomaly Target` 过滤无效对象，向 `Execute Anomaly Kill` 一次传入整批目标。单体技能可以使用单元素数组。
3. 如果存在等级高于攻击者的目标，本批无人被杀。参与反杀的上位目标中由最高级者反杀一次。没有反杀者或攻击者不可消灭时，本批抵消。同级目标仅抵消对自身的攻击。其他情况下，调查员和低等级且可消灭的怪异死亡。
4. 节点返回 Result 和 Killed Targets。反杀会中止攻击者的能力，在怪异组件的 `On Anomaly Death` 中处理死亡表现。死亡会停止 AI、动作和碰撞，保留 Actor 供蓝图控制遗骸。死亡后的实例不再参与冲突。
5. 日记一类的例外可开启 Indestructible 并关闭 Counter Kill。只有它的当前等级高于攻击者时才保护整批目标。

## 触发和调试

1. 在 `BP_AnomalyPawn` 或 `BP_AnomalyCharacter` 中查看 `Configure Anomaly → Initialize Anomaly`。配置连线为 `Anomaly Definition → Initialize Anomaly`。实例没有指定数据资产时会报错并停止初始化。共享组件先设置立场和等级，再授予全部有效能力，应用初始效果，最后按顺序尝试激活勾选的能力。空行会跳过，同一个能力类只采用第一行。效果按行处理。
2. 在 `AIC_Anomaly` 中查看 `Start Anomaly Behavior → Run Behavior Tree`。新怪异可以直接选择自己的树。需要主动使用的能力，由任务蓝图通过 `Get Ability System Component → Try Activate Ability by Class` 等节点触发。只把能力加进列表不会自动产生行为树分支。
3. 在子蓝图的 `BeginPlay` 中可绑定 `Anomaly Component → On Anomaly Ready`，等初始授予、效果、出生激活和已配置的行为树全部成功后读取属性。未接管时等待控制器。配置行为树的怪异必须使用 `AUWAnomalyAIController` 或其子类。接管同一实例时，AI 会按配置重新启动行为树，保留原有授予和效果，就绪事件只广播一次。通常无需重写 `Configure Anomaly`。如需重写，请保留父级调用。

## 以食人路灯为例

`StreetLamp/Blueprints/BP_FeedingLamp` 直接继承 `BP_AnomalyPawn`。它的 `Anomaly Definition` 引用 `StreetLamp/Data/DA_FeedingLamp`，在该资产中选择 `GA_FeedingLamp` 和 `BT_FeedingLamp`。吞噬能力的自动激活保持关闭，行为树判断灯下有人时才启动它。路灯专用的光圈、灯具和声音都由 `LampRule` 组件管理。

想给路灯增加常驻能力，可以在 `DA_FeedingLamp` 的能力列表中加一行，选好能力并勾选自动激活。原有吞噬行可以继续保留。只想修改某一盏灯时，复制一份数据资产并指定给该实例。想试一种全新的怪异，直接从两个公共父蓝图中选一个即可。

## 以无眼巡夜人为例

`Watchman/Blueprints/BP_Watchman` 直接继承 `BP_AnomalyCharacter`。实例指定路线，`Watchman/Data/DA_Watchman` 统一提供能力、行为树、听力、动作与复活参数。它沿用公共能力授予和等级裁决。蓝图中的 `AIC_Watchman` 使用听觉感知组件。

```mermaid
flowchart TD
    N[责任人和发声位置] --> H[AIC_Watchman 听觉]
    H --> R[WatchmanRule 按来源记录]
    R --> B[BB_Watchman]
    B --> T[BT_Watchman]
    T --> P[选择巡逻点与停步倾听]
    T --> M[移动到最后一次听到的位置]
    T --> W[GA_WatchmanWarn]
    T --> E[GA_WatchmanExecute]
    W --> A[敲击通知开始宽限期]
    A --> Z[同一回声区第二次回声]
    Z --> D[专属弱点永久死亡]
    E --> K[命中通知重新检查距离和遮挡]
    K --> C[公共等级裁决]
    C -->|受到上位反杀| L[遗留警棍]
    L -->|外部强声| V[震动后原地复活]
```

警告和处决由行为树按标签启动。两张 GA 在播放蒙太奇前先监听 `Event.Watchman.BatonImpact`。取消或中断会结束能力并解除动作锁定。警棍和噪声事件的名称统一定义在 `GameplayTags/UWGameplayTags`。具体摆放和复现方法见[无眼巡夜人试玩](../QA/Watchman.md)。

## 验证配置

在内容浏览器验证数据资产。怪异、GA 和 GE 等级最低为 1，抽象类、非法等级或缺少根节点的行为树会阻止初始化。空行和重复能力会提示。能力授予、效果应用或出生激活失败时会回收已授予的能力与持续效果，已执行的即时效果无法通用撤销。

冲突判定在初始效果生效后开放，出生 GA 可立即提交击杀。AI 的就绪事件仍等已配置的行为树成功启动后再广播。临时失去控制器不会让怪异免疫攻击。调查员和怪异共用配置校验，授予、应用效果或启动能力失败时回收本次授予的能力与持续效果。回收不撤销即时效果和已触发的玩法事件。

在编辑器自动化测试中运行 `TheUnwrittenRules.Anomalies.BlueprintSetup`，会在临时世界验证两个父蓝图的子类配置、移动、控制器接管、能力与效果清理，以及路灯子类更换数据资产的结果。路灯的具体玩法和断点见[食人路灯试玩](../QA/FeedingLamp.md)。
