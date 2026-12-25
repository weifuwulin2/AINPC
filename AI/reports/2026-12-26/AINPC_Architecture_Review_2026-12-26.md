# AINPC 整体架构评价

2026-12-26 · 余烬村 1.0 开发版 · UE 5.9 · 10 组 DeepSeek Flash 独立静态审查与跨模块复核

## 一、总体判断

**建议保留现有 AI 框架，优先修正行动结果与存档之间的不一致。** 对照[项目目标和 R01–R12](../../需求文档.md)，工程已经能让同一个角色根据时间、需求、情绪和危险自主换事做。最值得保留的是行动选择、动作执行和在线对话之间的分工。下一步要让玩家在第二天回来时，仍能从库存、村民态度和行动中看出昨天发生过什么。

| 要做的决定 | 评价 | 判断依据 |
| --- | --- | --- |
| 继续迭代八人村庄 | **适合** | 现成的职业、人格、情绪表能改变行动，交互点和战斗树各自承担执行。村庄通过启动参数和关卡隔离。 |
| 依靠现有存档支撑长期因果 | **有前提** | 双槽和物资守恒校验有价值。进食恢复可以先于扣粮发生，居民离场后可能无法继续保存，载入好感还可能生成新事件。 |
| 把导演生成的剧情当成稳定的世界事件源 | **暂缓** | 在动态组建场景的路径里，开场记录可满足自身的结束条件，小队、锚点和导演计数也可能失去同步。 |
| 直接扩到几十人或更多地图 | **先测量** | 近邻搜索、交互点查询和居民身份依赖当前规模与地图。静态审查不能给出人数上限。 |
| 拆成多个 UE 模块或替换决策框架 | **当前收益低** | 目前最明确的问题跨越状态写入点。先明确谁有权修改状态，再按实际复用需要拆分，符合 R08。 |

**如果只安排一次迭代，先做两件事。** 用“两人争最后一碗粥”验证吃饭有没有真实消耗，再用“一名村民离场后玩家又送了一袋煤”验证这袋煤能否保留到再次启动。这两项直接决定玩家能否相信世界反馈。

## 二、运行结构与状态归属

[工程描述](../../../AINPC.uproject)只声明一个 Runtime 模块 `AINPC`。本次十组是审查分工。源码里有 9 个直接继承 `UWorldSubsystem` 的类、2 个 `UTickableWorldSubsystem` 和 1 个 `UGameInstanceSubsystem`。下面按运行职责画出主要路径，省略 UI 展示和测试注入。箭头表示数据流或调用方向。

```mermaid
flowchart TD
    Start["Play.cmd → Play.ps1 → 第三人称地图"] --> Gate{"单机 + 指定地图 + Emberwatch"}
    Gate -->|满足| Village["Emberwatch · 居民、供给、见闻、玩家交付"]
    Gate -->|不满足| Normal["普通地图沿用原有装配"]
    Clock["GameMode → TimeManager"] --> Goals["职业日程 / 目标"]
    Clock --> Village
    Village -->|安装工作和防卫候选| AI["Utility AI 仲裁"]
    Goals --> AI
    Needs["代谢 / 人格 / 情绪"] --> AI
    Perception["感知 / 事件总线"] --> Mind["记忆 / 认知"]
    Mind <-->|可选异步请求| Model["DeepSeek"]
    Mind -->|意图与情绪| AI
    AI --> Work["Smart Object · 预约、移动、动画、恢复"]
    AI --> Fight["Attack → StateTree 或独立逃跑行动"]
    Work -->|观察槽位、动画、需求变化| Village
    Fight -->|伤害与死亡| Perception
    Village -->|快照与恢复| Save["VillageArchive A/B"]
    History["叙事历史"] <--> Director["导演 / 小队 / 场景锚点"]
    Director -->|角色与场景约束| Goals
```

| 状态 | 谁负责写入 | 交接处需要保持的约束 |
| --- | --- | --- |
| 日期与时刻 | [TimeManager](../../../Source/AINPC/Private/Subsystems/TimeManager.cpp#L16) 持有，GameMode 推进，读档恢复 | [GameMode](../../../Source/AINPC/AINPCGameMode.cpp#L14) 在 `Super::Tick` 前后比较时间，为原蓝图保留推进机会。切关、暂停、读档时要保持每帧只推进一次。 |
| 当前行动与战斗 | [UtilityAIComponent](../../../Source/AINPC/Components/UtilityAIComponent.cpp#L396) 决定切换，攻击行动持有树实例，角色控制蒙太奇和命中 | 高层行动退出后，旧目标、移动、伤害窗口与异步回调都应失效。 |
| 生理需求与公共库存 | `MentalState` 保存实时需求，[村庄工作逻辑](../../../Source/AINPC/Private/Ember/EmberDuty.cpp#L213)采样到居民，[`Village::Complete`](../../../Source/AINPC/Private/Ember/VillageLife.cpp#L26)执行生产与消费 | 岗位、动画和物资都满足才应结算。库存账平衡仍可能漏掉一次没有对应扣粮的恢复。 |
| 见闻、态度与记忆 | [目击](../../../Source/AINPC/Private/Ember/EmberwatchSubsystem.cpp#L218)写访问次数、信任和交付编号，声望组件写关系，控制器保存记忆 | 目击、听说、恢复历史数值应有不同效果。村档保存摘要，没有承诺恢复整段对话或战斗现场。 |
| 村庄与叙事 | [通用村落](../../../Source/AINPC/Private/Subsystems/NPCVillageSubsystem.cpp#L58)管理归属和初始关系，余烬村单独发现岗位并维护经济，导演分配临时场景 | `VillageID`、当次场景角色和存档居民 ID 用途不同。新地图复用时要显式对应。 |

[余烬村主循环](../../../Source/AINPC/Private/Ember/EmberwatchSubsystem.cpp#L295)累计至少 0.2 秒更新一次村务，约每 2 秒发现居民，每 12 秒或交付时尝试存档。它把工作和防卫动作装进已有控制器，保留 Utility AI 仲裁。当前维护压力集中在一个类上，`UEmberwatchSubsystem` 的成员函数分散在 9 个非测试实现文件中，共享居民、库存、现场对象、HUD 和存档状态。后续可先把物资操作留在已有的 `VillageLife` 里，让 UI 只读结算结果，减少跨文件直接改同一份状态的机会。

## 三、十组模块评价

主审文件按路径和职责分配，每个文件只计一次。各组另读相关调用方或接口。表内评价已对照本地源码复核。

| 组别 | 主审范围 | 文件 | 设计价值与主要限制 |
| --- | --- | ---: | --- |
| 01 | 工程、启动、模板变体 | 89 | [Build.cs](../../../Source/AINPC/AINPC.Build.cs#L11) 集中声明依赖，三个模板变体共 74 个文件。`Variant_Combat` 已是业务依赖，[同伴直接继承战斗角色](../../../Source/AINPC/Public/Characters/NarrativeCompanion.h#L20)。清理模板前要核对蓝图父类和资产引用。 |
| 02 | 控制器、目标、Utility AI | 13 | [评分](../../../Source/AINPC/Private/Base/UtilityActionBase.cpp#L122)保留日程加成、意图、人格和情绪，[切换](../../../Source/AINPC/Components/UtilityAIComponent.cpp#L442)考虑承诺期与惯性。极饿条件在[候选](../../../Source/AINPC/Components/UtilityAIComponent.cpp#L284)和[切换](../../../Source/AINPC/Components/UtilityAIComponent.cpp#L484)各写一次，调阈值时容易分歧。 |
| 03 | 时钟、人格、情绪、代谢 | 27 | [日程查找](../../../Source/AINPC/Components/GoalComponent.cpp#L305)覆盖跨午夜。[代谢](../../../Source/AINPC/Components/MetabolismComponent.cpp#L78)按现实秒分别乘 0.25、0.15、0.2，炉温按游戏小时扣。再次调日长时应同时验证每人每天的需求与供给。 |
| 04 | 感知、注意力、事件、记忆 | 13 | [记忆整理](../../../Source/AINPC/Components/MemoryComponent.cpp#L272)按快照 ID 删除，避免误删请求发出后新增的记忆。重要性阈值只记日志，实际整理另由容量和[定时器](../../../Source/AINPC/Controller/UtilityAIController.cpp#L318)触发。感知查找与执行查找口径有差异。 |
| 05 | 阵营、声望、选敌、传话与接力 | 18 | [转述](../../../Source/AINPC/Private/Ember/VillageNews.cpp#L34)排除同一交付的知情者，听者不能再传。直接好感、长期关系与村庄信任分别写入，尤其要防止读档产生新互动。 |
| 06 | 战逃、StateTree、伤害 | 14 | [攻击行动](../../../Source/AINPC/Private/Actions/Action_Attack.cpp#L64)管理树和退出清理，逃跑可独立胜出。当前要求 `ACombatEnemy`，复用到其他 Pawn 前应确认角色接口、动作通知和受击能力。 |
| 07 | 余烬村、交互、生产、持久化 | 22 | [预约与动作进度](../../../Source/AINPC/Private/Ember/EmberDuty.cpp#L236)防止仅靠到场就生产。餐位与食物是两种资源，居民名单也直接制约保存。此组优先级最高。 |
| 08 | 玩家输入、认知、对话与网络 | 11 | [玩家选择听者](../../../Source/AINPC/AINPCPlayerController.cpp#L122)、[请求只完成一次](../../../Source/AINPC/LLM/LLMCommunicator.cpp#L193)、[回复校验](../../../Source/AINPC/Components/CognitionComponent.cpp#L438)各有防护。输入焦点依赖控件名 `EditableTextBox_45`，改 UI 时要复验中文候选词与回车。 |
| 09 | 导演、叙事小队、同伴、通用村落 | 22 | [生成器](../../../Source/AINPC/Private/World/VillageSpawner.cpp#L220)与场景角色分工便于复用。动态场景创建、结束和资源释放之间缺少统一的成功或失败结果。 |
| 10 | 自动化与版本验证 | 18 | 发现 19 处自动化测试注册，涵盖底层与村庄。[分进程脚本](../../../Emberwatch/Verify.cmd#L5)能隔离参数和场景。缺少专项参数时部分用例直接返回成功，不能用注册数推断通过数。 |

## 四、优先处理的六个问题

优先级按当前村庄的影响面排序。**P1** 可能影响玩家已经做过的事，建议在继续扩玩法前处理。**P2** 主要影响特定配置、通用能力或规模扩展。下文的修复与用例均为建议，未写入已确认需求。

### P1 · 进食恢复和扣粮缺少同一次确认（R03、R08、R12）

**已有运行证据。** [UE 5.6.1 双日复测](../../../Saved/Logs/Clock48/EmberwatchVerify.log)在 5,760.07 秒内记录 `Eat=44`、`cooked 13`、`eaten 43`。初始 4 份加 13 锅各 3 份，共 43 份。两种计数相差 1，不能据此断言某个村民多吃了完整一餐。[首轮分析](Village_AI_Review_2026-12-26.md)的 97 与 50 来自另一轮，不能混用。

[原生恢复定时器](../../../Source/AINPC/Private/Actions/Action_SmartObject.cpp#L512)在交互中降低饥饿。[村庄结算](../../../Source/AINPC/Private/Ember/EmberDuty.cpp#L255)随后验证动画并观察饥饿下降，有餐才扣，没有餐仍增加工作和进食次数。`bSettled` 防止同次行动重复计数，却无法证明恢复对应哪份粮。

**最小改法与验收。** 先明确该餐是否消耗公粮。对公粮，在首次有效恢复前按居民和本次行动确认一份，后续恢复沿用同一结果。保留原动画和计时器。用两名村民、两个空座、一份公粮，分别在到达前、第一口前后打断。应只有一人获得公粮恢复，一份只扣一次，失败者释放预约。若将来允许自备食物，单独标明来源。

### P1 · 居民离场可能让后续进度停止保存（R02、R04、R07）

**代码路径明确，发生频率待验证。** [战斗角色死亡](../../../Source/AINPC/Variant_Combat/AI/CombatEnemy.cpp#L271)会停动作并[定时销毁](../../../Source/AINPC/Variant_Combat/AI/CombatEnemy.cpp#L345)。[Discover](../../../Source/AINPC/Private/Ember/EmberwatchSubsystem.cpp#L57)移除无效或失去控制器的居民。若此后名单持续不足 8 人，[Checkpoint](../../../Source/AINPC/Private/Ember/VillageArchive.cpp#L132)重置保存间隔后直接返回，未设置 [HUD 检查的失败标志](../../../Source/AINPC/Private/Ember/EmberPanel.cpp#L156)。旧槽可能仍然完好，玩家却以为后续的送煤、声望与时间已保存。

[双槽校验](../../../Source/AINPC/Private/Ember/VillageArchive.cpp#L10)还要求 8 人、唯一 ID 和物资守恒。直接放宽人数会把离场者携带的物资从账上丢掉。居民 ID 当前优先使用场景角色，回退到 Pawn 实例名，跨地图复用也需要验证稳定性。

**最小改法与验收。** 先区分初始化未就绪和持续无法保存，后者明确提示并保护旧槽。将可保存的居民记录与当前在场 Pawn 分开，再确定离场者货物归属。用隔离存档让携煤居民离场，等两轮发现后再交付，退出重开。核对存档代次、时间、库存、货物去向和提示。永久死亡是否跨档保留仍需产品决定。

### P1 · 恢复玩家好感会走一次真实互动的写入路径（R01、R06）

**条件性副作用。** [RestoreResident](../../../Source/AINPC/Private/Ember/VillageArchive.cpp#L120)在当前态度与存档不同时调用 `ModifyReputation` 补差。[该函数](../../../Source/AINPC/Components/FactionReputationComponent.cpp#L505)会更新关系显著性与最近互动时间、写[叙事历史](../../../Source/AINPC/Private/Subsystems/NarrativeHistorySubsystem.cpp#L87)并广播关系变化。最终好感值可以正确，旁听系统却可能把加载视为刚发生的关系改善或恶化。未发现据此断言每次加载都会重复加分的依据。

**最小改法与验收。** 参考[通用关系存档](../../../Source/AINPC/Private/Social/AINPCSocialSaveGame.cpp#L30)的校验后恢复方式，增加无互动副作用的恢复入口，同时更新数值及查询缓存。连续两次从同一档冷启动，在玩家行动前核对态度、关系事件数和显著性。随后真实交付一次，只给直接目击者记一次收益。

### P2 · 动态导演场景可能在开场时结束，仍占用名额（R02）

**仅针对动态组场路径。** 未证明当前余烬村关卡自然触发了这条路径。若计划依赖导演推进剧情，应将该项提前。

1. [导演创建场景](../../../Source/AINPC/Private/Subsystems/WorldDirectorSubsystem.cpp#L1054)使用空载荷的 `WorldDirector.Event` 作为结束条件，激活后增加计数，又向历史写入相同标签的开场事件。
2. [历史同步广播](../../../Source/AINPC/Private/Subsystems/NarrativeHistorySubsystem.cpp#L39)。在小队已订阅且场景激活时，[空载荷只需标签匹配](../../../Source/AINPC/Private/Subsystems/NarrativeSquadSubsystem.cpp#L259)，[完成检查](../../../Source/AINPC/Private/Subsystems/NarrativeSquadSubsystem.cpp#L333)可立即结束该场景，也可能波及使用同一条件的其他场景。
3. [导演回收计数](../../../Source/AINPC/Private/Subsystems/WorldDirectorSubsystem.cpp#L1180)依赖事件描述含 `ended`。动态路径直接写锚点占用，小队结束则依赖 [AssignedAnchor](../../../Source/AINPC/Private/Subsystems/NarrativeSquadSubsystem.cpp#L665) 释放。另一条[预设组场路径](../../../Source/AINPC/Private/Subsystems/NarrativeSquadSubsystem.cpp#L568)才明确写回该引用。
4. 即使没有可用锚点或演员而提前返回，[调用方仍会记入剧情、发提示并更新冷却](../../../Source/AINPC/Private/Subsystems/WorldDirectorSubsystem.cpp#L913)。

**最小改法与验收。** 组场成功返回小队 ID，失败不消耗剧情机会。用带 ID 的结束通知统一释放锚点、计时器、名额和角色约束。依次运行三场，确认开场不自结束，结束后同一锚点可以复用。再并行开两场，结束其中一场不能影响另一场。无演员时应无提示和冷却变化。

### P2 · 评分认为附近有资源，执行却可能找不到可用位置（R03、R10）

[食物和床位评分输入](../../../Source/AINPC/Private/Base/UtilityActionBase.cpp#L692)查感知记忆，未命中时[枚举全场 Actor 再按 150 米过滤](../../../Source/AINPC/Components/SensoryComponent.cpp#L1018)。[执行](../../../Source/AINPC/Private/Actions/Action_SmartObject.cpp#L99)从 Pawn 出发，在 50 米内查[注册表和空槽](../../../Source/AINPC/Private/Subsystems/SmartObjectManager.cpp#L52)。若动作表启用了这些输入，远处或已满的位置可能让评分过于乐观。

**最小改法与验收。** 分清“知道在哪里”和“此刻能预约”，让后者与执行共享只读查询，实际进入时再抢占。分别放置 70 米外唯一的床、近处满床、空床和不可达床。记录候选分、预约、失败退避、释放和全场扫描次数。保留观察与记忆的限制，避免让所有村民天然知道全部资源。

### P2 · 通用评分与村庄专用判断能力不一致（R04、R05、R09）

[通用评分输入](../../../Source/AINPC/Private/Base/UtilityActionBase.cpp#L556)中的自身血量、目标血量、弹药和掩体仍为常量。[IsTargetPlayer](../../../Source/AINPC/Private/Base/UtilityActionBase.cpp#L584)要求目标是 Pawn 且网络模式不为单机，余烬村却只在单机启用。若某动作依赖该项，单机中的真实玩家也会得到 0。[村庄防卫](../../../Source/AINPC/Private/Ember/EmberDefense.cpp#L184)独立读取健康、人格、情绪和敌对关系，因此已有战逃表现不能证明通用输入正确。

**最小改法与验收。** 先查动作表实际引用，优先接通已使用的输入。以玩家控制权判断玩家身份，健康读取现有战斗组件。固定其他条件，分别用玩家、普通 NPC、低血量敌人和无目标检查输入、最终得分和真实行动。未使用的弹药与掩体暂不扩建。

## 五、实施顺序与验收依据

| 顺序 | 建议交付 | 判断是否有效 |
| --- | --- | --- |
| 1 · 先加可复现测试 | 在隔离档复现争餐、离场、冷启动，记录行动起点、居民 ID、库存前后值、保存代次和关系事件来源 | 能区分一次动作的多次恢复、重复结算、保存跳过和读档副作用。 |
| 2 · 修正状态交接 | 先统一公粮确认，再处理保存失败提示、离场持久化和关系恢复 | 三个 P1 用例通过，旧双槽损坏回退仍可用。普通第三人称关卡和离线启动保持原状。 |
| 3 · 按下一项玩法选择投入 | 依赖剧情则先修导演生命周期。扩人口则先测交互查询与[邻居遍历](../../../Source/AINPC/Private/Ember/EmberwatchSubsystem.cpp#L176)。 | 建议在独立测试场景对照 8、16、32 人，固定场景、帧率条件和在线开关，比较游戏线程 P95、每秒全场扫描、可见性检测及预约失败率。人数是测量点，不代表容量承诺。 |
| 4 · 回到玩家体验 | [Verify.cmd](../../../Emberwatch/Verify.cmd) 分进程回归，另做开启渲染的近景、中文输入法和打包版冒烟检查 | 除产量外，记录缺餐和熄火时长、最长连续极饿、每人孤独达到上限的时长。核对动画中断、挥击命中、回车单发与听者身份。 |

[双日测试](../../../Source/AINPC/Private/Ember/EmberLiveTest.cpp#L120)已检查跨日、骨骼移动和生产，值得保留。但“添煤超过四次”不能说明炉火持续多久。另有[未带参数就提前成功](../../../Source/AINPC/Private/Ember/VillageChatTest.cpp#L23)的场景测试。建议汇总每个进程实际进入的场景、关键断言和跳过原因。[本地 HTTP 对话桩](../../../Emberwatch/VerifyChat.py#L21)适合查发送次数、路由和返回处理，不能代替输入法或真实在线回复质量验收。

## 六、审查范围与证据边界

- **源码快照**　当前工作树基于 `cb28e6b`，含未提交修改。10 个独立 `deepseek-flash` 请求均返回完整审查意见，主审范围共 247 个文件，含 123 个 CPP、121 个头文件、3 个 C# 构建文件。另核对工程声明、启动和验收脚本、关键配置、[看板](../../FEATURES.md)与[已有报告](Emberwatch_Report.md)。审查期间日程测试文件发生变化，已按更新后的[48 分钟断言](../../../Source/AINPC/Private/Ember/VillageScheduleTest.cpp#L115)复核。
- **证据分层**　[UE 5.9 编辑器](../../../Saved/Logs/UE59-Editor.txt)和[游戏](../../../Saved/Logs/UE59-Game.txt)的本机 Win64 Development 日志均显示构建成功。上文双日数字来自 UE 5.6.1 独立副本。本轮审查没有启动编译、实机或打包测试。日志位于本机 `Saved`，清理目录后这些链接可能失效。
- **复核排除**　未采纳“死亡后必然继续出招”和“对话超时永久阻塞”。[角色死亡处理](../../../Source/AINPC/Variant_Combat/AI/CombatEnemy.cpp#L278)明确停止检测与行动，清理认知请求。[认知组件](../../../Source/AINPC/Components/CognitionComponent.cpp#L193)有时间上界，[最新回复](../../../Source/AINPC/Components/CognitionComponent.cpp#L438)在检查过期前即清理等待状态。
- **边界**　未逐一解析二进制蓝图、地图、行为树资产和数据表，无法从 C++ 单独判定每个配置是否启用。涉及具体角色、资产、表现或性能的推断，均需在对应地图复测。本文不变更原始需求和验收标准。
