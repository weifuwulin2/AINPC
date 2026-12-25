# AINPC 架构与查错入口

UE 5.9 · 2026-12-26 核对 · [项目配置](../AINPC.uproject) · [模块依赖](../Source/AINPC/AINPC.Build.cs) · [岗位归属](agents/OWNERSHIP.md) · [架构评审](reports/2026-12-26/AINPC_Architecture_Review_2026-12-26.md)

**先判断运行环境。** 项目只有一个 AINPC Runtime 模块。通用 NPC、模板角色和余烬村在同一模块内编译，启用条件各不相同。六个部门是开发分工。下列路径以仓库根目录为起点。

## 启动与每帧运行

- [普通游戏模式](../Source/AINPC/AINPCGameMode.cpp)与蓝图配合推进 [TimeManager](../Source/AINPC/Private/Subsystems/TimeManager.cpp)。检查时间问题先排除每帧重复走时。
- [Play.cmd](../Emberwatch/Play.cmd) 调用 [Play.ps1](../Emberwatch/Play.ps1)，传入第三人称地图、`-game` 和 `-Emberwatch`。[村庄 Tick](../Source/AINPC/Private/Ember/EmberwatchSubsystem.cpp#L295) 只处理 PIE/Game 的单机世界，开始运行后检查关卡名和启动参数。首次通过后恢复存档、布置场景、登记设施并订阅受击事件。
- 村务累计 0.2 秒更新一次，约 2 秒重新发现居民。时间驱动晨会、炉温与农田，玩家交付后居民分别处理危险、陪伴、工作、携货与目击。居民仍由原控制器选行动。`EmberwatchSubsystem` 的方法跨 `Private/Ember/` 多个文件，查方法名比只读同名 cpp 更完整。

## 从输入到结果

| 要追的变化 | 主要路径及状态归属 | 常见误判 |
|---|---|---|
| 谁持有角色状态 | [UtilityAIController](../Source/AINPC/Controller/UtilityAIController.cpp#L34) 创建感知、记忆、认知、人格、情绪显示、代谢、目标、Utility 组件。战斗角色的 [CombatEnemy](../Source/AINPC/Variant_Combat/AI/CombatEnemy.cpp) 创建 NPCDefinition | 显示挂在角色身上不代表组件归 Pawn。换角色后检查失效引用。 |
| 谁知道一件事 | SensoryComponent、AttentionBudgetComponent、事件总线 → MemoryComponent。村庄另有 Observe、VillageSight、VillageNews，关系由声望组件和村庄各自维护 | 传话和亲眼目击的范围不同，读档恢复不能重复加分。 |
| 谁决定下一步 | MetabolismComponent、MentalState、GoalComponent、人格和职业表 → [EvaluateAndDecide](../Source/AINPC/Components/UtilityAIComponent.cpp#L236) → UtilityActionBase 与具体行动 | 先看候选是否装入，再查评分和中断条件。村庄还要查 [InstallDuties 与 DutyScore](../Source/AINPC/Private/Ember/EmberDuty.cpp#L94)。 |
| 为什么没吃上饭 | SmartObjectManager 与 SmartObjectComponent 提供槽位 → [Action_SmartObject](../Source/AINPC/Private/Actions/Action_SmartObject.cpp) 执行 → [CommitMeal](../Source/AINPC/Private/Ember/EmberDuty.cpp#L249) 复查当前行动、预约与交互 → [Village::Complete](../Source/AINPC/Private/Ember/VillageLife.cpp#L43) | 餐位、口粮与真正吃下是不同事实。工作库存与需求恢复分开核算。 |
| 追击、伤害和撤退 | EmberDefense 或 [Action_Attack](../Source/AINPC/Private/Actions/Action_Attack.cpp) → UtilityCombatTree → [战斗树](../Content/AI/ST_UtilityCombat.uasset) → 战斗角色与动画通知、伤害检测。Action_Flee 独立参与竞争 | 树被替换后检查旧目标、导航、蒙太奇、伤害窗口和回调。 |
| 对话与反思 | AINPCPlayerController、PlayerDialogueWidget、VillageSpeech → [CognitionComponent](../Source/AINPC/Components/CognitionComponent.cpp) → [LLMCommunicator](../Source/AINPC/LLM/LLMCommunicator.cpp)。旧 StartDreaming 读取记忆快照后异步回写 | 模型服务也有导演等独立调用方。旧 Dreaming 已存在，统一预算、可追溯认知与战略试验以看板为准。 |
| 社会与叙事 | NPCVillageSubsystem 管归属，WorldDirectorSubsystem、NarrativeSquadSubsystem 和场景锚点管临时场景，余烬村另有 VillageCouncil、VillageRelay | 不混用场景角色、村庄身份和运行时 Pawn。结束场景要检查名额。 |
| UI、存档和重启 | EmberPanel 展示村况，[VillageArchive](../Source/AINPC/Private/Ember/VillageArchive.cpp) 维护双槽村档，AINPCSocialSaveGame 是另一条社会存档路径 | 村庄摘要不能还原完整聊天和战斗现场。核对读档、携货、回退和时钟。 |

## 修改前查哪些文件

- `Source/AINPC/Components/`、`Controller/`、`LLM/` 部分头文件与实现同目录。其余重点查 `Public/` 声明和 `Private/` 实现。通过[岗位表](agents/ORGANIZATION.md)或 `route.py` 查询入口。
- 配置先核对 [原始 DataTable](../Content/AINPC/Datatable/) 和实际蓝图引用。`Variant_Combat` 被 [NarrativeCompanion](../Source/AINPC/Public/Characters/NarrativeCompanion.h) 等使用。其余 Variant 也在模块构建路径内，删模板前要核对蓝图父类、软引用与地图。
- 原有设计见 [docs/design](../docs/design/)，工程经验见[架构笔记](project_notes.md)。以当前源码、资产和实测判定实现状态。后续规划见[七阶段计划](需求文档.md#当前七阶段开发计划)。
- 测试在 `Private/Test/` 和 `Private/Ember/*Test*.cpp`。核对 [Verify.cmd](../Emberwatch/Verify.cmd) 专项参数与实际执行日志。编辑器测试见 [UE 5.9 MCP](skills/ue59_mcp.md)。
