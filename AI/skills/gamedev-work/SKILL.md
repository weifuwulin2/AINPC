---
name: gamedev-work
description: 在 AINPC（余烬村）项目按需调度 DS01–DS20 的 DeepSeek Flash 并发任务，由 Codex 审查、集成和验收。适用于 /gamedev-work、UE 5.9 开发与 MCP 测试、评审和维护。
---

# /gamedev-work

从当前工作目录向上找到 `AINPC.uproject`。以此为根目录读取项目文件，不能按技能安装目录猜测目标。若当前目录不在 AINPC 中，使用用户明确指定的 AINPC 工作区。

1. 读 `AGENTS.md`、`AI/项目规则.md`、`AI/FEATURES.md`、`AI/需求文档.md`，依项目规则展示看板。先核对当前分支、引擎版本和目标文件。余烬村 UE 5.9 的进度不能当成旧分支的实际实现。仅输入命令时，汇报 `AI/task.md` 中的状态与可继续项，不恢复暂停开发。
2. 依 `AI/agents/DISPATCH.md` 选择咨询、文档、评审、测试、开发或维护。查 `AI/ARCHITECTURE.md` 定位数据流。用 `AI/agents/ORGANIZATION.md` 确定职责，`AI/agents/OWNERSHIP.md` 确定文件归属。只取相关行。指定岗位和写入范围各自独立。
3. **查岗工具**　可从项目根目录运行下列只读查询。位于 Source 时给脚本路径加 `../`。输出是候选岗位，脚本不调用模型，不写项目。无 Python 时直接查表。
   ```powershell
   py -3 AI/skills/gamedev-work/scripts/route.py R17
   py -3 AI/skills/gamedev-work/scripts/route.py DS06
   py -3 AI/skills/gamedev-work/scripts/route.py Source/AINPC/Private/Ember/EmberDuty.cpp
   py -3 AI/skills/gamedev-work/scripts/route.py --check
   ```
4. **实际派工**　对已授权的开发、修复或明确要求的员工任务，使用 [DeepSeek 执行流程](DEEPSEEK.md) 和 `scripts/dispatch.py`。Codex 根据目标选择最少岗位，制作 JSON 任务单，先 `plan`，再 `run`。同一批只派独立工作，按需要限制并发。由 DeepSeek Flash 编写游戏代码与测试。只查岗位不能算已派工。普通咨询、调度本身、仅本地操作或用户禁止联网时不要发送外部请求。
   - 查岗时一并查看[英灵殿 · 荣耀榜](../../英灵殿/荣耀榜.md)的相关案例。按实际需要在任务单的 `experience` 中选 0–3 个有效编号，先核对使用条件。验收后由 Codex 决定表彰与收录，注明个人贡献、复核证据、失败和修正过程。不把模型自述直接当成经验。
   - 实际派发前检查允许发送的文件片段、敏感信息和输出上限。优先开发环境凭据。当前项目已确认沿用本机启动器凭据时可用 `--launcher-key`。禁止将密钥写入任务或日志。
   - Codex 核对 `summary.json`、各岗 `receipt.json`、`response.json` 和 `candidate.diff`。不得直接执行模型返回的命令。逐项审查、在根目录检查补丁再集成，跑测试。退回时给出具体失败证据，只重派需要修正的岗位。收到子任务时只执行该单并回传证据。
5. **验收**　编辑器测试先读 `AI/skills/ue59_mcp.md`，复用已打开的 UE 5.9。确认版本、地图、PIE 和村庄启动条件。评审或维护选用 `AI/skills/` 对应工作流。仅按授权修改、提交或推送。
6. **交接**　如实区分岗位建议、真实调用、已实现、已验收。按项目规则记录进度、未覆盖用例和下一步。
