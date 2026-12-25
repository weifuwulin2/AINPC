# 派工与交接模板

以下 YAML 适合阅读和交接。实际联网时由 Codex 按[执行流程](../skills/gamedev-work/DEEPSEEK.md)生成 JSON 数组，示例见[荣耀榜挑战任务单](../skills/gamedev-work/荣耀榜挑战.json)。角色档案由调度器附加，read 仅填路径或行区间，editor 取 none，依赖任务分批安排。执行器回执与下方人工验收摘要分开记录。

Codex 每次给一个执行者一份单。可直接复制下方 YAML 作为任务消息。填好字段，删除无关说明。实际范围以本次用户指令为准。只读任务保持 write_files 为空，只有指定操作者能使用编辑器做交互测试。

```yaml
id: "<唯一任务号 / 子任务号>"
mode: review  # review | test | docs | develop | maintenance
owner: "<一个 DS 编号>"
role: "<从 ORGANIZATION.md 摘取该岗位职责和验收重点>"
goal: "<用户希望看到的结果>"
requirements: []  # R 编号、阶段，或工程维护
read: []          # 项目相对路径、相关函数和前置结果
write_files: []   # 精确到文件或 UE 资产，未列出的一律只读
constraints: []   # 保留项、禁止项和外部调用限制
depends_on: []
editor: none      # none | inspect | test
acceptance: []    # 初始条件、动作、可观察结果
verify_by: Codex  # 独立复核者
```

**执行者指令**　遵循项目规则，只做本单工作。先核对输入、前置结果和原有差异。遇到共享文件冲突、需要扩大范围或无法复现时，回报证据和需要协调的事项。不要自行分派、切换分支、提交、推送或改动其他任务。回传以下结果。

```yaml
id: "<原任务号>"
result: unverified  # passed | failed | blocked | unverified
changes: []         # 路径、理由、影响，或只读发现
checks: []          # 实际命令或 MCP 操作、环境、预期、实测和日志位置
risks: []           # 未验证、兼容性与回滚注意
next: "<交接对象和可直接执行的下一步>"
```

**调度记录由 Codex 填写**　记录实际执行端、派发状态、回执依据和独立验收结论。不粘贴凭据或完整请求。未派发、已派发、已回传和已验收分别记录。若会话中断，用任务号匹配已有结果，确认没有仍在执行的写入后再重派。

## 只读示例（不在执行队列中）

```yaml
id: example-r17
mode: review
owner: DS07
role: 检查 Utility AI 的候选筛选与职业偏好
goal: 找到守卫缺粮时不能煮粥的第一处排除条件
requirements: [R17]
read: [Source/AINPC/Private/Ember/EmberDuty.cpp, Source/AINPC/Components/UtilityAIComponent.cpp]
write_files: []
constraints: [只读, 不恢复开发, 不调用游戏内模型]
depends_on: []
editor: none
acceptance: [指出候选进入评分前的条件及源码位置, 区分职业限制和材料不足, 标注推断和实测]
verify_by: Codex
```
