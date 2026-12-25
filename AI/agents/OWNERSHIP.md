# 岗位、需求和源码归属

版本前缀标注模块存在的基线。例如 `5.6:NarrativeDirectorSubsystem` 属于旧版，`5.9:EmberDuty` 属于余烬村开发版。检查器按 AINPC.uproject 的引擎版本核对必备模块，当前工作区实际存在的每个源文件始终必须有唯一负责人。

每行是一份岗位档案，配合[专责与验收表](ORGANIZATION.md)使用。第二列是参与的需求，按问题选择主责。第三列匹配 Source 下文件去掉最后一层扩展名的名称，末尾 `/` 匹配完整目录名。第四列给出跨岗位交接。需求关联可以重叠，源码默认归属唯一。归属用于协调，写入范围以派工单为准。

| 岗位 | 关联需求 | 源码名或目录 | 工作边界与交接 |
|---|---|---|---|
| DS01 | R01 R06 | SensoryComponent AttentionBudgetComponent EventBusSubsystem EventTypes 5.9:VillageSight | 交给 DS02 事件、感知者与来源，不能把全村信息直接当作个人见闻。 |
| DS02 | R01 R20 | MemoryComponent SocialTypes | 用记忆 ID 对接 DS03。先区分重复来源与独立事件，跨档语义联系 DS16。 |
| DS03 | R18 R20 | CognitionComponent | DS04 对话与 DS05 请求需协调这里的写入。判断交 DS02，战略建议交 DS08 复查。 |
| DS04 | R06 R18 | Action_TalkTo 5.9:VillageSpeech | 与 DS16 分开排查收件人、输入提交、上下文和答复。 |
| DS05 | R19 R18 R20 | LLMCommunicator AINPCSettings | 与 DS03、DS15 盘点游戏调用，向 DS18 提供脱敏用量。开发派工走独立客户端，单独统计，不在任务材料里传密钥。 |
| DS06 | R17 R03 | MetabolismComponent EngineManagedValues MentalStateFields MentalStateNames UNPCMentalState | 从 DS10 组件读战斗值，给 DS07 同一读取口径，不维护第二份实时属性。 |
| DS07 | R17 R10 R05 | UtilityAIComponent UtilityAIController TargetSelectionSubsystem 5.9:EmberDuty NPCQueryHelpers | 管候选和评分。同文件中的进食扣餐与 DS14 协同，行为退出与 DS12 协同。 |
| DS08 | R15 R17 R18 | GoalComponent | 失效或已满足的目标不再坚持。先交 DS07 重新仲裁，再执行动作。 |
| DS09 | R05 R09 R10 | PersonalityComponent PersonalityConfig ProfessionTypes BackstoryConfig EmotionEvaluator EmotionMatrixConfig EmotionTypes MentalStateInterpolation SentimentMapping 5.9:VillageEmotion | 复验职业表和人格权重，保留 DS06 属性来源。 |
| DS10 | R04 R11 R16 | Action_Attack Action_Flee 5.9:UtilityCombatTree 5.9:DamageDetectionComponent 5.9:CombatStatsComponent 5.9:EmberDefense MonsterComponent Variant_Combat/ | 保护同伴的战斗父类。通知时机和命中窗口由 DS13 协同验证。 |
| DS11 | R03 R13 R16 R17 | SmartFoodActor SmartObjectComponent SmartObjectInterface SmartObjectManager Action_SmartObject | 预约对象与实际目标一致。DS12 处理退出，DS14 核对库存。 |
| DS12 | R13 R03 R15 | UtilityActionBase Action_Patrol | 与 DS07 协调基类评分，与 DS11 核对打断后释放，向 DS08 返回失败原因。 |
| DS13 | R03 R11 R16 | EmotionDisplayComponent EmojiConfigDataAsset | 动画资源、工具与 IK 逐项指定路径。Variant_Combat 下的通知与 DS10 串行改。 |
| DS14 | R14 R12 R17 | 5.9:EmberwatchSubsystem 5.9:VillageLife 5.9:VillageRelay TimeManager 5.9:VillageScene 5.9:VillageMarkers 5.9:BuildingBase | 和 DS16 配合时钟与持久化，和 DS07 对照 CommitMeal、Work、Complete。 |
| DS15 | R01 R02 R06 | FactionReputationComponent FactionHelpers FactionSubsystem FactionTypes SocialGameplayTags 5.9:ReputationReactionSubsystem WorldDirectorSubsystem 5.6:NarrativeDirectorSubsystem WorldDirectorTypes 5.9:NarrativeHistorySubsystem NarrativeSquadSubsystem 5.9:NPCVillageSubsystem PlayerSquadSubsystem NarrativeCompanion 5.9:VillageCouncil 5.9:VillageNews NarrativeSceneAnchor 5.9:VillageAnchor 5.9:VillageScenarioTypes 5.9:VillageSpawner | 区分村民、场景和阵营标识。对接 DS01 的知情范围和 DS16 的恢复语义。 |
| DS16 | R06 R07 R08 R12 | AINPC AINPC.Build AINPC.Target AINPCEditor.Target AINPCCharacter AINPCGameMode AINPCPlayerController AINPCHelpers NPCDefinitionComponent 5.9:AINPCSocialSaveGame 5.9:VillageArchive 5.9:EmberPanel DialogueWidget PlayerDialogueWidget Variant_Platforming/ Variant_SideScrolling/ | 管启动、玩家、UI、存档和模板依赖。修改时钟需 DS14 复核。 |
| DS17 | R03 R13 R14 R16 | Test/ 5.9:VillageChatTest 5.9:VillageEmotionTest 5.9:VillageInteractionTest 5.9:VillageNativeTest 5.9:VillageRelayTest 5.9:VillageScheduleTest 5.9:VillageTests | 记录实际执行的专项与启动参数，避免把跳过当通过。所有功能均可指定独立复测。 |
| DS18 | R09 R19 | ContextLODTypes 5.9:EmberLiveTest | 区分离线模拟与渲染，报告人数、时长和版本，给 DS05 用量对照。 |
| DS19 | - | - | 维护 Git 和 AI/maintenance/。先确认差异范围，再写中文日志，按授权提交或推送。 |
| DS20 | - | - | 维护 AI/agents/、AI/skills/ 与索引。按复现证据修订流程，文件增删后复查覆盖。 |

**新文件**　先按职责选择负责人，更新第三列后运行技能的 `route.py --check`。新增同名文件若归属不同，改用相对 Source 的完整文件路径匹配。角色经验关联到实际任务或报告，通用经验由 DS20 提炼为 Skill。无需为每人复制任务队列。
