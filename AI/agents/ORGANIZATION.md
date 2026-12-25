# AINPC 团队与模块负责人

[英灵殿 · 荣耀榜](../英灵殿/荣耀榜.md) 展示经过 Codex 验收的代表作与跨岗位传承记录。

制作人决定玩法与优先级。Codex 拆分任务、确定共享接口、审查差异、集成并最终验收。DeepSeek Flash 按下表承担 6 个部门的 20 个岗位。岗位 ID 用于指定职责，实际执行者与调用状态另记在[任务单](TASK.md)。

**按问题选主责，按影响范围找协作。** 每行独立可检索。模块名是查找源码或资产的线索，不能据此获得整个目录的写权限。先读[调度规则](DISPATCH.md)。

| 岗位 | 部门 | 专责 | 查找入口 | 交付时重点证明 |
|---|---|---|---|---|
| DS01 | 认知与语言 | 感知、注意力、目击、刺激过滤 | SensoryComponent、AttentionBudgetComponent、EventBusSubsystem、VillageSight | 遮挡、距离、朝向和消息来源决定谁知道 |
| DS02 | 认知与语言 | 记忆、检索、快照、遗忘、证据链 | MemoryComponent、FMemoryItem、SocialTypes | 重复转述去重，整理和读档不丢有效依据 |
| DS03 | 认知与语言 | Dreaming、认知反思、反证、战略建议 | CognitionComponent | R20 判断能修正，R18 建议可拒绝，迟到回复不污染角色 |
| DS04 | 认知与语言 | 对话内容、语义、上下文、村民互聊 | Action_TalkTo、VillageSpeech、CognitionComponent 的对话逻辑 | 回答符合知情范围，离线仍有台词 |
| DS05 | 认知与语言 | LLM 通信、提示词、结构化输出、预算、并发与降级 | LLMCommunicator、各请求入口 | R19 预留和结算一致，后台耗尽仍保护玩家额度 |
| DS06 | 自主决策 | 统一属性、代谢、五类需求、修饰 | MetabolismComponent、UNPCMentalState、CombatStatsComponent 的读取接口 | 自身与目标分开，零值、缺失、换角色可区分 |
| DS07 | 自主决策 | Utility AI 候选、动机、评分与仲裁 | UtilityAIComponent、UtilityAIController、EmberDuty、TargetSelectionSubsystem | R17 同一行为支持多种动机，评分不占位或结算 |
| DS08 | 自主决策 | Planning、短链、持续目标、失败改选 | GoalComponent、行动结果反馈 | R15 遇险后能继续、改选或放弃，普通失败离线恢复 |
| DS09 | 自主决策 | 人格、情绪、日程、职业倾向 | PersonalityComponent、EmotionEvaluator、DT_EmotionalMatrix | 同条件对照实际行动，保留跨午夜日程 |
| DS10 | 战斗与交互 | 战逃、StateTree、伤害、追击与走位 | UtilityCombatTree、Action_Attack、Action_Flee、DamageDetectionComponent、EmberDefense | 换敌或退出清理攻击和回调，实际命中才扣血 |
| DS11 | 战斗与交互 | Smart Object、Gameplay Tag、独立槽位与预约 | SmartObjectComponent、SmartObjectManager、Action_SmartObject | 保留原标签和槽位，争用只产生一个持有人 |
| DS12 | 战斗与交互 | Action 生命周期、导航、接近、朝向、中断与退出 | UtilityActionBase、移动与完成回调 | R13 失败、死亡、换行动释放占用，旧回调无效 |
| DS13 | 战斗与交互 | 动画、蒙太奇、通知、IK、工具和表情 | AnimNotify、EmotionDisplayComponent、Work_Farm、角色动画资产 | 近景对齐，播放进度与实际生效时点一致 |
| DS14 | 世界与系统 | 时间、生产、库存、资源结算、公共设施 | EmberwatchSubsystem、TimeManager、VillageLife、VillageRelay | R14 输入输出守恒，中断或重入不重复结算 |
| DS15 | 世界与系统 | 关系、阵营、传话、协作、导演与叙事 | VillageNews、VillageCouncil、ReputationReactionSubsystem、WorldDirectorSubsystem、NarrativeSquadSubsystem | 区分目击与转述，关系不重复计分，场景释放名额 |
| DS16 | 世界与系统 | 玩家控制、UI、输入、存档、启动 | EmberPanel、PlayerDialogueWidget、VillageArchive、AINPCPlayerController、Emberwatch/Play.cmd | 中文选字与提交分离，旧档兼容，保留原启动方式 |
| DS17 | 质量与性能 | 自动化、独立复测、故障及边界回归 | AINPCRegressionTests、Village*Test、Emberwatch/Verify.cmd | 能复现问题，用相同条件验证修复与未受影响路径 |
| DS18 | 质量与性能 | 长测、供需、性能、人口和 Token 分析 | EmberLiveTest、Saved/Logs、UE 性能工具 | 写清人数、时长、渲染模式、对照数据及异常原因 |
| DS19 | 工程维护 | Git、分支、差异、冲突、中文提交日志、发布记录 | git diff、CHANGELOG.md、AI/maintenance/GIT_COMMIT_MESSAGES.md | 区分拟提交与已提交，核对范围、回滚和推送结果 |
| DS20 | 工程维护 | Skill、流程、知识复用、索引 | AI/skills/、AI/README.md、AI/agents/ | 可按步骤复现，注明版本、失败处理与验证证据 |

## 共享模块的写入顺序

| 共享位置 | 默认统筹 | 协作方式 |
|---|---|---|
| CognitionComponent | DS03 | DS04 提供对话改动，DS02 核对证据，DS05 维护请求接口。单次由指定的一人写该文件。 |
| UtilityActionBase / EmberDuty | 分别 DS12 / DS07 | DS06 提供属性，DS08 处理后续目标，DS11 验证可用性，DS14 结算。 |
| CombatStatsComponent / 攻击通知 | 战斗数值由 DS10 维护，动画资产由 DS13 维护 | DS06 只接读取，DS13 提供生效时点，DS10 复核真实命中。 |
| 关卡、蓝图、表格、存档格式 | 按受影响的行为指定一人 | 先确认引用者和兼容性，禁止多人并行覆盖二进制。 |

模型只提供认知、语言或建议。DS08 检查计划可行性，DS07 仲裁行动。只有实际执行成功才由对应系统改变世界。普通日常与失败恢复须能离线运行。
