# 调查员全身动作

## 试玩

用 UE 5.8 打开 `/Game/TheUnwrittenRules/Maps/FirstDistrict/L_LampStreet`，从默认出生点开始游戏。低头查看双腿和摆臂。用 WASD 走动，按住左 Shift 冲刺，按住左 Ctrl 蹲行，松开后站起。面向出生点左前方的低栏，在一步内按空格翻越。空地、高墙、双手支撑不足或落点被挡时不会起跨。

## 人物和动画蓝图

以下相对路径从内容浏览器的 `Content/TheUnwrittenRules` 开始。

- `Player/Blueprints/BP_Investigator` 仍负责输入。Mesh 使用 UE 模板的 Manny 和 `ABP_Investigator`，FirstPersonMesh 使用 `ABP_InvestigatorView`。两套网格共用一份姿势。镜头过栏时的下看角度可在角色默认值中用 Vault Look Down 调节，设为 0 可关闭。
- `Player/Animations/ABP_Investigator` 的 AnimGraph 包含站姿和蹲姿的八向混合、步频、蹲起混合与过栏采样。Blend Space 水平轴为方向角，纵轴 0 为待机，1 为行走，2 为冲刺。碰撞、体力、站姿和翻越时间由角色提供。
- `ABP_InvestigatorView` 复制身体姿势，使用第一人称模板的 Control Rig。蹲伏与翻越时逐渐减弱站姿修正。只在本机视图隐藏头部。
- 动作集由 `ABP_Investigator` 的 Default Motion 和 Preferred Motion 选择。缺少本机样例时自动使用 Template 目录中的 UE 模板移动及项目制作的蹲伏、翻越。两套动作可使用相同的输入和地图，外观有所不同。

## 在本机生成 GASP 动作

从 [Fab](https://www.fab.com/listings/880e319a-a59e-4ed2-b268-b32dac7fa016) 获取 UE 5.8 的 Game Animation Sample。在工程根目录编译好 Editor 目标，关闭编辑器后运行以下 PowerShell 命令，按本机安装位置修改两个路径。

```powershell
$editor = "D:\software\ue\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
$sample = "D:\UE_project\GameAnimationSample"
& $editor "$PWD\TheUnwrittenRules.uproject" -run=UWImportGasp "-GaspProject=$sample" "-EnablePlugins=PoseSearch,MotionWarping,AnimationWarping" -nullrhi -unattended -nop4 -nosound -NoLiveCoding
```

编辑器命令使用样例的 IK 重定向器生成 27 个原地片段、两个混合空间和一个动作集。动作包括站立与蹲姿待机、八向走、跑和蹲行，以及双手撑栏。胶囊体负责避障和位移，画面根据栏杆高度、支撑点和落点还原过栏轨迹。项目继续使用 CharacterMovement，无需运行样例角色或连接网络。

已有完整动作集时，命令会保留本地文件。需要重建时请先关闭 UE，将 `Content/TheUnwrittenRules/Player/Animations/LocalGASP` 整个移到工程外备份，再运行命令。该目录由 Git 忽略，请勿将 Fab 样例或重定向生成的源资源提交到公开仓库。参见 [Fab 标准许可](https://www.fab.com/eula) 和 [UE 模板示例许可第 5 条](https://www.unrealengine.com/eula/unreal)。

在编辑器的自动化测试中运行 `TheUnwrittenRules.Player.Animation`，可检查两套网格、动画蓝图、备用动作和已安装的本地轨迹。
