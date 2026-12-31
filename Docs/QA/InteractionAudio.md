# 门和物品音效

在 UE 的 `/Game/TheUnwrittenRules/Gameplay/Interaction/Audio` 中试听。可重新导入的音频位于 [ArtSource/Audio](../../ArtSource/Audio)，格式为 48 kHz、16 位、单声道 PCM。调整玩家听感时优先修改 `DA_Door`、`DA_Stone`、`DA_Mirror` 和 `DA_Chair` 中的播放参数。AI 仍使用游戏事件的响度、传播范围和门洞遮挡。

## 试听检查

- 慢开全程约 3 秒，松手应在 0.08 秒内淡出。快开只带短促的铰链摩擦，快速关严或碰到障碍时再听撞击。敲门只有一次短促敲击。
- 从外面拉锁住的门听把手晃动。内侧拨门栓时，上锁的落栓较沉，解锁的回弹较亮，两者主冲击都在约 0.25 秒。对照滑栓到位的时间。
- 在同一地面分别轻放、丢下、投掷。石头是短而硬的碰撞，木椅多一层低频。每次有效反弹单独触发。镜子沿用原音效。

## 门推动物品时的摩擦声

`S_ScrapeChair`、`S_ScrapeMirror` 和 `S_ScrapeStone` 是单独制作的原创合成循环，分别模拟木腿拖动、镜框和玻璃共振、砂石擦地。每条为 2.24 秒的单声道 PCM。UE 中勾选循环并使用内联加载。推门的摩擦声与物品落地撞击分开。各资产「推动」中的摩擦音量、AI 响度和传播半径可以独立调整。试听时对比慢推、快推和门被卡住的情况，松手或停止后摩擦声应很快淡出。

| 物品 | 播放增益 | 最大 AI 响度 | 最大半径 |
| --- | ---: | ---: | ---: |
| 石头 | 0.43 | 0.56 | 9.5 米 |
| 镜子 | 0.66 | 0.74 | 15 米 |
| 木椅 | 0.92 | 0.93 | 22 米 |

## 门和物品撞击的录音来源

从 Pixabay 上的 Freesound Community 条目筛选，采用对应作者在 Freesound 发布的 [CC0](https://creativecommons.org/publicdomain/zero/1.0/) 录音的高质量试听版。各段经剪切、调速、滤波、分层混音和电平调整。下表列出作者页和筛选入口。

| UE 音效 | 作者与录音 | Pixabay 条目 |
| --- | --- | --- |
| `S_DoorSlow`、`S_DoorFast` | [WavJunction.com 456763](https://freesound.org/people/WavJunction.com/sounds/456763/) | [木门铰链](https://pixabay.com/sound-effects/household-gate-door-drawbridge-wooden-creaky-opens-closes-hinge-99788/) |
| `S_DoorKnock` | [FrostyFrost 348371](https://freesound.org/people/FrostyFrost/sounds/348371/) | [木门敲击](https://pixabay.com/sound-effects/household-wooden-door-knock-102902/) |
| `S_DoorImpact` | [LampEight 402465](https://freesound.org/people/LampEight/sounds/402465/)、[Breviceps 449955](https://freesound.org/people/Breviceps/sounds/449955/) | [厚重关门](https://pixabay.com/sound-effects/household-door-open-close-heavy-wooden-hard-loud-creak-seal-theatre-79144/)、[木头闷响](https://pixabay.com/sound-effects/film-special-effects-wooden-thud-mono-6244/) |
| `S_DoorLocked`、`S_DoorBoltLock`、`S_DoorBoltUnlock` | [Barnface 333250](https://freesound.org/people/Barnface/sounds/333250/)、[weyhingj 144069](https://freesound.org/people/weyhingj/sounds/144069/) | [门栓](https://pixabay.com/sound-effects/household-deadbolt-and-doorknob-lock-83170/)、[把手与锁](https://pixabay.com/sound-effects/film-special-effects-door-handle-and-lock-77140/) |
| `S_ImpactStone` | [alegemaate 364711](https://freesound.org/people/alegemaate/sounds/364711/)、[lolamadeus 179360](https://freesound.org/people/lolamadeus/sounds/179360/) | [石块落地](https://pixabay.com/sound-effects/film-special-effects-stone-dropping-6843/)、[碎石碰撞](https://pixabay.com/sound-effects/film-special-effects-small-rock-and-stone-hits-2-33843/) |
| `S_ImpactChair` | [shaundoe91 575538](https://freesound.org/people/shaundoe91/sounds/575538/)、[Breviceps 449955](https://freesound.org/people/Breviceps/sounds/449955/) | [椅子倒地](https://pixabay.com/sound-effects/household-chair-fall-down-94357/)、[木头闷响](https://pixabay.com/sound-effects/film-special-effects-wooden-thud-mono-6244/) |
