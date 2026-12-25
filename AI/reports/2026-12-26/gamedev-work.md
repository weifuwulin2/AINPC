# gamedev-work 首次验收

2026-12-26 · [技能](../../skills/gamedev-work/SKILL.md) · [运行架构](../../ARCHITECTURE.md) · [分工](../../agents/ORGANIZATION.md)

| 检查 | 结果 |
|---|---|
| 技能加载入口 | 项目 AGENTS.md 和 .agent/workflows/gamedev-work.md 指向同一正文。本机 Codex 技能目录通过目录联接指向项目版本，已从该路径运行查岗工具。未验证客户端重新加载后的斜杠菜单。 |
| 岗位覆盖 | `route.py --check` 核对 6 个部门、20 个岗位、R01–R20，Source 下 124 个 cpp、121 个头文件和 3 个 cs 文件各归一人。归属是团队安排，未逐个验证对应玩法。 |
| 结构与查岗 | skill-creator 的 quick_validate 通过。派工单、回执、只读示例能解析。R19、DS06、EmberDuty.cpp、VillageArchive.cpp、R20 五项查询返回预期，DS00 与未知文件均被拒绝。 |
| 独立只读试跑 | 从 Source 输入“守卫为什么缺粮时不煮粥？只查原因，不改，不启动游戏”。命中 DS07 和 [InstallDuties](../../../Source/AINPC/Private/Ember/EmberDuty.cpp#L126) 中的职业筛选。未改代码、未启动游戏。 |
| UE 5.9 | 现有 AINPC 进程与 MCP 关卡、PIE 状态已只读核对。该进程没有 `-Emberwatch`。本次未测试 PIE 启停或村民玩法。 |
| 实际派工 | 本轮未调用 DeepSeek Flash。岗位检索与真实模型执行分开，后续开发前仍需检查可用通道。 |

## 清理范围

清除早期实习任务、两份冲刺计划和一份求职策略。替换失效工具指令，保留开发、功能、评审、维护四份工作流。清除旧文件清单、Test 下的构建缓存、三份截断或占位的生成草稿和七份依赖已移除 EmberStory.h 的临时代码。保留设计文档、其余有参考价值的草稿、历史需求、验收材料和提交记录。游戏源码、资产、配置和玩家存档不在本轮修改范围内。
