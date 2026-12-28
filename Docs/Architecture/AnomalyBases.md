# 用蓝图创建怪异

在内容浏览器打开 `Content/TheUnwrittenRules/Anomalies/Shared`。右键父蓝图，选择 **Create Child Blueprint Class**，把子蓝图保存在对应怪异的目录里。

| 父蓝图 | 适合的怪异 | 内置组件 |
| --- | --- | --- |
| `BP_AnomalyPawn` | 固定在原地的路灯、钟、镜子 | 场景根组件，按需添加模型与传感器 |
| `BP_AnomalyCharacter` | 需要行走、巡逻、追赶的怪异 | 胶囊、骨骼网格体组件、Character Movement |

两类父蓝图都继承了能力系统、怪异属性集和 `Anomaly Component`。共享控制器为 `AIC_Anomaly`。父蓝图默认没有能力、效果和行为树。移动型需要在子蓝图中指定模型和动画，使用寻路时还需要关卡提供导航数据。

## 在子蓝图中配置

打开子蓝图，点 **Class Defaults（类默认值）→ Anomaly**。如果选中了模型或碰撞体，先切回类默认值。修改后编译并保存，重新运行游戏即可检查新生成的实例。

| 字段 | 使用方法 |
| --- | --- |
| `Anomaly Id` | 填写稳定的怪异类型名。同类实例可以共享名称 |
| `Anomaly Level` | 设置初始等级，最低为 1。效果可以修改 GAS 属性 `AnomalyLevel`，用组件的 `Get Anomaly Level` 读取当前值 |
| `Disposition` | 可选 `Anomaly.Disposition` 下的 `Helpful`、`Neutral` 或 `Hostile`，供能力和行为判断使用 |
| `Initial Abilities` | 点 **+**，在每行选择一个 Gameplay Ability 类。展开行设置 `Level`，勾选 `Activate on Spawn` 可在初始化时尝试激活一次 |
| `Initial Effects` | 点 **+** 选择 Gameplay Effect 类，展开设置 `Level`。效果依次施加给自己，持续时间、叠加和生效条件由效果资产决定 |
| `Behavior Tree` | 选择一棵主行为树，控制器使用树上指定的黑板。留空即可只运行 GAS |

能力等级、效果等级和怪异等级分别配置。等级和立场提供可查询的数据，怪异之间的胜负规则由后续具体玩法决定。

## 触发和调试

1. 在 `BP_AnomalyPawn` 或 `BP_AnomalyCharacter` 中查看 `Configure Anomaly → Initialize Anomaly`。共享组件先设置立场和等级，再授予全部有效能力，应用初始效果，最后按顺序尝试激活勾选的能力。空行会跳过，同一个能力类只采用第一行。效果按行处理。
2. 在 `AIC_Anomaly` 中查看 `Start Anomaly Behavior → Run Behavior Tree`。新怪异可以直接选择自己的树。需要主动使用的能力，由任务蓝图通过 `Get Ability System Component → Try Activate Ability by Class` 等节点触发。只把能力加进列表不会自动产生行为树分支。
3. 在子蓝图的 `BeginPlay` 中可绑定 `Anomaly Component → On Anomaly Ready`，等初始授予和效果完成后再读取属性。接管同一实例时，AI 会按配置重新启动行为树，保留原有授予和效果。通常无需重写 `Configure Anomaly`。如需重写，请保留父级调用。

## 以食人路灯为例

`StreetLamp/Blueprints/BP_FeedingLamp` 直接继承 `BP_AnomalyPawn`。它在类默认值中选了 `GA_FeedingLamp` 和 `BT_FeedingLamp`。吞噬能力的自动激活保持关闭，行为树判断灯下有人时才启动它。路灯专用的光圈、灯具和声音都由 `LampRule` 组件管理。

想给路灯增加常驻能力，可以先创建它的子蓝图，在继承的能力列表中加一行，选好能力并勾选自动激活。原有吞噬行可以继续保留。想试一种全新的怪异，直接从两个公共父蓝图中选一个即可。

在编辑器自动化测试中运行 `TheUnwrittenRules.Anomalies.BlueprintSetup`，会在临时世界验证两个父蓝图的子类配置、移动、控制器接管、能力与效果清理，以及路灯子类删掉或增加配置的结果。路灯的具体玩法和断点见[食人路灯试玩](../QA/FeedingLamp.md)。
