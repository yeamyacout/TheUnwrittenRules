# The Unwritten Rules 工程目录

在 UE 内容浏览器打开 `Content/TheUnwrittenRules`，对应包路径 `/Game/TheUnwrittenRules`。**添加第一份实际资源时再创建对应文件夹。** 不预建空目录，也不用 `.gitkeep` 占位。移动已有 UE 资产时请使用内容浏览器并修复重定向。

## 常用资源

| 要找的资源 | 相对路径 |
| --- | --- |
| 固定型、移动型怪异父蓝图和共享控制器 | `Anomalies/Shared/BP_AnomalyPawn`、`BP_AnomalyCharacter`、`AIC_Anomaly`。参见[怪异配置说明](AnomalyBases.md) |
| 食人路灯的初始配置 | `Anomalies/StreetLamp/Data/DA_FeedingLamp` |
| 食人路灯和它的 GAS 能力 | `Anomalies/StreetLamp/Blueprints/BP_FeedingLamp`、`Anomalies/StreetLamp/Abilities/GA_FeedingLamp` |
| 食人路灯的行为树、黑板和任务 | `Anomalies/StreetLamp/AI`，从 `BT_FeedingLamp` 开始，任务蓝图在 `AI/Tasks` |
| 路灯模型、材质与音效 | `Anomalies/StreetLamp` 下的 `Art/Meshes`、`Art/Materials`、`Audio` |
| 游戏模式和玩家控制器 | `Core/Framework/BP_UWGameMode`、`Core/Framework/BP_UWPlayerController` |
| 输入动作和按键映射 | `Core/Input/Actions`、`Core/Input/Contexts/IMC_Exploration` |
| 街区地图 | `Maps/FirstDistrict/L_LampStreet` |
| 调查员的初始属性、能力和效果 | `Player/Data/DA_Investigator` |
| 调查员能力蓝图 | `Player/Abilities/GA_Sprint`、`GA_Crouch`、`GA_Vault` |
| 交互能力和提示 | `Player/Abilities/Interaction/GA_Interact`、`GA_Throw` 和 `UI/Interaction/WBP_InteractionPrompt` |
| 物理交互物品 | `Gameplay/Interaction/Blueprints` 与 `Gameplay/Interaction/Data`。参见[交互测试与配置](../QA/Interaction.md) |
| 调查员和动画蓝图 | `Player/Blueprints/BP_Investigator`、`Player/Animations/ABP_Investigator`、`Player/Animations/ABP_InvestigatorView` |
| 街区共用材质 | `Shared/Materials/Masters/M_LampStreetBlockout` |

## 调查员配置

在 `Player/Blueprints/BP_Investigator` 的 Class Defaults 中选择 **Investigator Definition**。每次生成角色时用所选数据资产初始化体力和速度，授予初始能力并应用初始效果。勾选“生成时自动激活” 的能力在角色进入游戏并被接管后尝试激活一次。换调查员时可以在生成前指定另一份资产。

- 在 `DA_Investigator` 的 **体力** 分组中，`冲刺每秒消耗体力` 和 `每秒恢复体力` 分别设置冲刺每秒消耗和自然恢复每秒回复的体力点数。两项独立于最大体力，设为 0 可停用对应行为。`体力恢复延迟` 仍以秒为单位。
- 在 `Core/Framework/BP_UWPlayerController` 的 **Ability Inputs** 中将布尔型 IA 映射为唯一的 `Input.*` 标签。移动、视角仍使用独立的二维动作。
- 在 `DA_Investigator` 的 **能力与效果 → 初始能力** 中选择 GA，填写对应的输入标签和能力等级。输入标签精确匹配，常驻能力可以留空。冲刺、蹲伏和翻越依次使用 `Input.Sprint`、`Input.Crouch` 和 `Input.Vault`。
- 新增按键能力时，在 `IMC_Exploration` 为 IA 配置按键，然后更新上述两处列表。移动能力蓝图的 **End On Input Release** 控制松键是否结束动作。翻越由组件通知结束。
- 数据资产类型在 `Player/Data/UWInvestigatorDefinition`，能力行在 `Player/Abilities/UWInvestigatorAbilityGrant.h`，通用能力授予与回收在 `GAS/Types/UWGrantedHandles`。

## 新增资源的归类建议

下表仅供新增文件时选址。单个怪异专用的能力和行为树跟随该怪异存放，多个怪异共用时再考虑放入公共目录。

| 资产 | 放置位置 |
| --- | --- |
| 框架、输入动作、映射、公共数据 | Core |
| 调查员蓝图、镜头、身体动作、手持表现 | Player |
| 通用行为树、黑板、EQS、任务、服务和装饰器 | AI |
| 共用能力、效果、提示和能力集 | GAS |
| 共用规律、感知和生态配置 | Anomalies/Shared |
| 单个怪异专用资源 | Anomalies/名称，按 Blueprints、Data、Abilities、Art 分组。专用行为树可在该怪异下增加 AI |
| 门窗、物理互动、交互位置 | Gameplay/Interaction |
| 工具和遗物定义 | Items |
| 日记、证据、录像、评分逻辑资源 | Investigation |
| 界面、样式、字体、图标 | UI |
| 时间、天气、数据层和遭遇配置 | World |
| 正式地图、首街区与测试地图 | Maps/Town、Maps/FirstDistrict、Maps/Tests |
| 测试夹具和功能测试资产 | Tests |
| 幸存者、建筑场景、共享材质和纹理 | Characters、Environment、Shared |
| 声音、特效和过场 | Audio、FX、Cinematics |

## 怪异源码和 GameplayTag

在 `Source/TheUnwrittenRules` 下，`Public` 放声明，`Private` 放实现。两边按相同职责归类。

| 相对目录 | 内容 |
| --- | --- |
| `GameplayTags` | 在 `UWGameplayTags.h` 声明命名空间，在 `UWGameplayTags.cpp` 集中注册原生 GameplayTag |
| `Anomalies/Base` | 固定型 Pawn 和移动型 Character |
| `Anomalies/Data`、`Anomalies/Types` | 怪异数据资产类与初始配置结构体 |
| `Anomalies/Components` | 共享初始化、授予能力和应用效果 |
| `Anomalies/Attributes` | GAS 怪异属性集 |
| `Anomalies/AI`、`Anomalies/AI/Tasks` | 共享控制器和行为树任务 |
| `Anomalies/StreetLamp`、`Anomalies/StreetLamp/Abilities` | 灯具感知与表现组件、吞噬能力 |

在 C++ 中包含 `GameplayTags/UWGameplayTags.h`，例如通过 `UWGameplayTags::State::Anomaly::FeedingLamp::Active` 访问 `State.Anomaly.FeedingLamp.Active`。编辑器仍可直接选择这些原生标签。

## 工程外层

- Source/TheUnwrittenRules 仍是唯一已注册的游戏模块。Public 放对外头文件，Private 放实现和内部测试。
- Source/TheUnwrittenRulesEditor 存放编辑器工具和自动化校验。Plugins 下 UWCore、UWAbilities、UWAnomaly、UWInteraction、UWInvestigation、UWWorld 是预留目录，尚无插件描述文件和构建模块。
- ArtSource 存放 Sculta、Blender、纹理及音频源件。公开提交前核查分发权限和 LFS 配置。
- Docs 存放架构、设计和测试文档。Scripts 存放构建与测试脚本。
