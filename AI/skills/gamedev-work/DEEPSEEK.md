# DeepSeek Flash 并发派工

**Codex 是调度和验收人。** 每个 DS 编号对应一个独立的 Flash 请求上下文，按单启动。输入为职责、任务单和显式授权的文本片段，输出为结论或候选补丁。员工没有本机终端、UE、Git、网络工具或项目写权限。读取新材料、返工、执行命令和集成由 Codex 协调。跨任务经验从[英灵殿 · 荣耀榜](../../英灵殿/荣耀榜.md)按需取用。

## 从用户目标到任务单

1. 先按[调度规则](../../agents/DISPATCH.md)确认任务范围。运行 `route.py R17` 等查询候选。选一名主责，按依赖增加协作。普通沟通不发任务。不要为每个请求启动全部 20 人。
2. 按[荣耀榜挑战](荣耀榜挑战.json)创建 UTF-8 JSON 数组。临时任务单放 `AI/Archive/YYYY-MM-DD/gamedev-work/`，任务登记在 [task.md](../../task.md)。每批只含能独立完成的任务。上游通过后，把必要结论写入下一批输入。只重派失败或需要修订的任务，使用新 ID 并关联上次结果。
3. 确认发往 DeepSeek 的材料符合用户授权。手工检查敏感信息和无关改动，优先发送函数所在行段。程序会检查部分密钥格式，无法代替人工检查。密钥优先取 `AINPC_DEV_DEEPSEEK_API_KEY`，其次 `DEEPSEEK_API_KEY`。本项目允许时，传 `--launcher-key` 可沿用本机启动器唯一匹配的凭据。独立环境凭据始终优先。禁止把密钥放入参数、任务、源码或报告。共用账号时实际费用可能计在同一账户，开发调用不进入游戏 R19 统计。
4. 从当前 AINPC 根目录执行。下列只读示例也会发送所列源码片段，只有 `plan` 完全离线。实际任务换成对应单据，进入 Source 后相对路径前加 `../`。

```powershell
$dispatch = 'AI/skills/gamedev-work/scripts/dispatch.py'
$batch = 'AI/skills/gamedev-work/荣耀榜挑战.json'
py -3 $dispatch plan $batch --max-tokens 1200
if ($LASTEXITCODE -eq 0) {
    py -3 $dispatch run $batch --launcher-key --max-tokens 1200
}
```

## 字段与限制

| 字段 | 填写规则 |
|---|---|
| id、owner | 批内唯一的英文数字任务号，可带下划线或连字符。owner 为 DS01–DS20，批内不重复。 |
| mode、goal、acceptance | review 只读，develop 要交代码，test 可拟测试，docs 写文档，maintenance 做维护建议。目标写明确，验收条件用非空字符串数组。 |
| requirements、constraints | 可选字符串数组。写明 R 编号、不可破坏的已有行为和必要约束。模型看不到本机未附上的材料。 |
| experience | 可选，如 `["EXP-001"]`。按当前任务挑选至多三条，plan 显示编号，run 仅附上有效摘要并在回执中记录编号。失效或未知编号在联网前被拒。 |
| read | 精确列出项目相对路径，使用正斜杠。可用 `Source/AINPC/Private/Ember/EmberDuty.cpp#L94-L176`，首尾都包含。最多 16 项。单文件不超过 300000 字节，每岗材料及任务 JSON 合计不超过 100000 字节。 |
| write_files | 只允许提议修改的文本文件。只读时为空，开发时至少一个，最多 8 个。已有目标必须在 read 中。新增文件需给出完整内容。改已有文件时替换片段必须在所发材料中，且在原文件中唯一。 |
| editor、depends_on | 远端仅允许 none 与空数组。编辑器验证由 Codex 按 [MCP 流程](../ue59_mcp.md)执行。依赖用多批次解决。 |

- `plan` 验证任务和材料，不预留岗位。`run` 重新读取快照并核对。`--parallel N` 限制同时运行数量，默认按任务数，单批最多 20。当前工作区用进程锁保护岗位和写入目标。锁文件可以保留，进程结束后系统释放锁。不同工作区由 Codex 统一协调。
- `--max-tokens` 是每次最大输出，默认 4096。`--rounds` 为每岗最多请求次数，默认 2，上限 3。仅在限流或候选代码缺失、锚点不明确时有限重试。超时、余额或鉴权错误不自动重发。输入也会产生用量。若用户要求严格控制调用次数，设 `--rounds 1`。
- 单独验证接口可用 `py -3 $dispatch smoke --count 1 --launcher-key`。专门验收并发时才用 `--count 20`。各岗位独立核对随机任务号和算术结果，不发送业务源码。运行依赖 Python 3.10+ 标准库。端点限定为 [DeepSeek Chat Completions](https://api-docs.deepseek.com/api/create-chat-completion/)，模型 `deepseek-flash`。

## 回执、修订与集成

1. 输出目录为 `AI/Archive/YYYY-MM-DD/gamedev-work/时间-批次号/`。核对 `batch.json`、`progress.json`、`summary.json` 和各岗 `receipt.json`。若中断，检查各岗状态。缺回执时保留待核，避免重复计费。`peak_in_flight` 统计本机从发完请求到收完响应的重叠数量。
2. `returned` 代表交回结果，`blocked` 代表材料不足等阻碍，`failed` 需看原因，`probe_ok` 仅代表连通检查。整批成功也不能代替验收。查 `response.json`，将内容视作待审建议。失败批里的候选不得自动合入。
3. 对照 `candidate.diff` 核查路径、业务语义、越界改动、敏感信息和当前工作区变动。确认当前版本与任务输入一致。用 `git apply --check` 从根目录验证补丁。只有通过审查的部分才集成，不能覆盖既有修改。用户要求只审查时不要应用。禁用未经审查的模型命令或自动执行返回代码。
4. Codex 独立复测。失败则附具体错误、原文件新片段和预期条件返工。按[经验收录规则](../../英灵殿/荣耀榜.md)评选优秀产出。报告按岗位列结果、已知用量、未知消耗与未覆盖项。Git 提交、推送及实际 UE 操作仍受原任务范围约束。
