---
description: AINPC 已授权开发、修复、集成与回归。
---

# 开发流程

1. Codex 按[调度规则](../agents/DISPATCH.md)核对本轮边界、当前阶段、原有改动和最小复现。先检查原有组件、数据表、蓝图及村庄扩展点。跨系统任务使用[功能开发](feature_development_protocol.md)。
2. 按[派工单](../agents/TASK.md)指明可写文件、依赖、保留项和验收用例。DeepSeek Flash 实现代码和测试，回传实际差异及检查结果。已有明确授权的工作直接推进。
3. Codex 核对差异与需求，执行[评审](code_review_protocol.md)，按依赖集成并在匹配的构建中独立验收。失败时带最小复现和日志返回原岗位修复，重测原用例与相关回归。
4. 按[维护流程](maintenance_protocol.md)更新实际进度，记录未通过或未执行项。用户要求暂停时保存交接点。
