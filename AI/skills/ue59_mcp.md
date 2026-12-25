---
description: 在已打开的 AINPC UE 5.9 编辑器进行 MCP 检查、PIE 测试和结果核验。
---

# UE 5.9 编辑器测试

适用于关卡、蓝图、交互、战斗、UI 和表现验证。优先复用现有 AINPC 编辑器与 `unreal_ainpc` MCP。只由本轮指定的一名操作者控制编辑器。

## 进入前

1. 调用 `list_toolsets`、`describe_toolsets` 和 `describe_tools` 确认工具与参数。用 `call_tool` 调用下表中的工具。核对 UE 版本及加载的 .uproject 路径和本次工作区一致。多实例时先确认连接对象。不能用主工程窗口验收尚未集成的其他工作区变更。
2. 读当前关卡、PIE 状态和与用例相关的对象。用户已有试玩时保留现场，不随意停掉、注入操作或重置。只读检查无需启动 PIE。不覆盖未保存内容，不为测试擅自保存资产、切图、关闭或重启编辑器。
3. 若有 C++ 改动，先确认当前进程加载了本次构建。无法确认时将本次结果标为旧版本或待复测，使用已构建的匹配实例补测。必要时使用独立测试存档，避免污染玩家进度。

| toolset_name | tool_name | 目的 |
|---|---|---|
| EditorToolset.LevelToolset | GetCurrentLevel | 只读当前地图，参数为空对象 |
| EditorToolset.EditorAppToolset | IsPIERunning | 只读试玩或模拟状态，参数为空对象 |
| EditorToolset.EditorAppToolset | StartPIE / StopPIE | 仅控制本轮发起的会话，操作后复查状态并等待世界就绪 |

## 选择测试环境

- 普通关卡、资产引用和蓝图属性先在现有窗口检查。需要真实输入、命中、动画或运行时状态时，再根据当前工具能力使用 PIE、运行日志、输入及截图工具。编辑器世界和 PIE 世界分别取证。
- 余烬村先核对 [EmberwatchSubsystem.cpp](../../Source/AINPC/Private/Ember/EmberwatchSubsystem.cpp) 的启动条件。当前需要 `Lvl_ThirdPerson` 和进程参数 `-Emberwatch`，还要确认村庄确实初始化。仅打开相同地图不能证明村民已运行。
- 当前进程缺少条件或 MCP 不可用时，保留用户窗口，按用例使用 [Play.cmd](../../Emberwatch/Play.cmd) 的独立游戏或 [Verify.cmd](../../Emberwatch/Verify.cmd) 的专项。先核对参数与存档隔离，离线测试禁用游戏模型。主回归可从根目录运行 `.\Emberwatch\Verify.cmd -quiet`，核对对应日志、测试名、结果及退出码。
- `-NullRHI` 的自动化结果不能证明近景、渲染或实际输入法选字正常。中文输入用真实输入法验证候选确认、回车仅一次、收件人正确。直接注入字符串只证明文本路径。

## 退出与证据

释放本轮按键和临时观察，结束自己启动的测试，复核编辑器状态。记录工程、构建、地图、模式、前置条件、步骤、预期与实测、证据位置、未覆盖项。工具报错先重新发现工具并检查连接，再选择能覆盖同一用例的替代路径。区分连接成功、测试已运行与行为通过。

**验证范围**　[2026-12-26 记录](../FEATURES.md#验收记录)覆盖项目、关卡和 PIE 状态的只读检查。本轮未实际调用 StartPIE、StopPIE 或执行游戏回归。
