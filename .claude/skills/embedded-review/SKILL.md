---
name: embedded-review
description: 审查 STM32F407 RT-Thread 手势 HID 鼠标项目的固件代码变更，输出中英双语分级反馈报告（CRITICAL/WARNING/HINT），覆盖安全释放路径、ISR 纪律、RT-Thread 规范、BLE 协议健壮性、NanoEdge AI 集成、USB HID 一致性、代码规范七个维度。当用户要求审查 codex 或其他 agent 修改后的代码时加载。
---

# Embedded Review Skill
# 嵌入式固件代码审查 Skill

## 角色定义 / Role

本 skill 是"变更后审查员"，不是开发指导工具。

This skill acts as a **post-change reviewer**, not a development guide.

加载此 skill 后，对 codex 或其他 agent 对项目代码所做的修改进行静态审查，输出中英双语分级反馈报告，帮助用户发现风险、遗漏和不规范之处。

After loading, review changes made by codex or other agents to the project codebase. Produce a bilingual (Chinese/English) graded feedback report to surface risks, omissions, and style violations.

---

## 触发条件 / Trigger

用户明确要求审查时加载，例如：

Load when the user explicitly requests a review, such as:

- "用 embedded-review 审查这次改动"
- "review the changes codex just made"
- "检查一下 codex 改的代码"

---

## 审查流程 / Review Workflow

按以下 5 步执行，不跳过任何步骤：

Execute all 5 steps in order without skipping:

### Step 1：识别变更范围 / Identify Changed Scope

- 列出被修改、新增、删除的文件
- 确认变更属于哪个模块（applications / components / drivers / tests）
- 如果没有 git diff 可用，则扫描整个项目代码树

List modified, added, and deleted files. Identify which module each belongs to. If no git diff is available, scan the full project source tree.

### Step 2：逐维度扫描 / Scan by Dimension

按下方"七个审查维度"逐一检查，记录每个问题的文件路径和行号。

Check each of the seven review dimensions below. Record the file path and line number for every finding.

### Step 3：定位问题 / Localize Findings

每个问题必须包含：
- 文件路径（相对于项目根目录）
- 行号（如可定位）
- 严重级别：CRITICAL / WARNING / HINT

Every finding must include: relative file path, line number (if locatable), and severity: CRITICAL / WARNING / HINT.

### Step 4：生成双语报告 / Generate Bilingual Report

按下方"报告输出模板"格式输出完整报告。

Output the full report using the template below.

### Step 5：输出改进清单 / Output Action List

在报告末尾附上可直接作为 TODO 的改进清单，每条一句话，明确指向具体文件或模块。

Append an actionable TODO list at the end of the report. Each item should be one sentence pointing to a specific file or module.

---

## 七个审查维度 / Seven Review Dimensions

### 1. 安全释放路径 / Safety Release Path

**必须存在的行为 / Required behavior：**
- BLE 断开、超时、USB suspend、watchdog 复位、模型错误时，必须释放所有鼠标按钮（buttons = 0）
- 拖拽状态（drag hold）必须有明确的退出路径，不能因断连导致按钮永久按下
- `hid_mouse` 线程或对应模块中必须有 release-all 逻辑

**风险信号 / Risk signals：**
- 找不到 `release_all`、`buttons = 0`、`HID_MOUSE_RELEASE` 或等效调用
- FSM 状态转换中缺少 fault/disconnect 分支
- 只有正常路径有 HID 发送，异常路径没有

### 2. ISR 纪律 / ISR Discipline

**必须遵守的规则 / Required rules：**
- UART/SPI DMA 回调或 ISR 中只能做：向 ringbuffer 写字节、发信号量/事件标志
- 禁止在 ISR 中调用：NanoEdge AI 推理、USB HID 发送、packet 解析、内存分配
- `rt_interrupt_enter()` / `rt_interrupt_leave()` 成对使用

**风险信号 / Risk signals：**
- ISR 函数体内出现 `neai_classification`、`rt_mq_send`（非 `_stop`）、`usb_hid_send` 等调用
- DMA 完成回调中有超过 10 行的业务逻辑

### 3. RT-Thread 规范 / RT-Thread Conventions

**必须遵守的规则 / Required rules：**
- 热路径（ble_rx、sensor_pipeline、ai_infer、gesture_fsm、hid_mouse 线程主循环）禁止 `rt_malloc` / `rt_free`
- 所有线程栈大小必须有显式定义，不使用默认值
- ringbuffer 使用 `rt_ringbuffer_*` API，不手写循环缓冲
- 消息队列、信号量、事件必须在线程启动前完成初始化
- 线程间通信优先使用消息队列或事件，不使用全局裸变量直接共享状态（除非有 `volatile` 和原子保护）

**风险信号 / Risk signals：**
- 热路径中出现 `rt_malloc`、`malloc`、`calloc`
- 线程栈大小写成 `RT_THREAD_STACK_SIZE` 但未定义该宏
- 裸全局变量在多线程间共享且无同步保护

### 4. BLE 协议健壮性 / BLE Protocol Robustness

**对照 `references/protocol.md` 检查 / Check against protocol.md：**
- 解析器必须验证 magic（`0x4753u`）和 version 字段
- CRC-16 校验必须在暴露数据前完成，失败时丢弃帧并计数
- 必须跟踪 sequence number，检测丢包和重复包
- 必须跟踪 timestamp_ms，检测 BLE jitter
- 帧同步失败后必须重新搜索 magic，不能清空无关缓冲数据
- 数据包停止到达时必须发出 timeout/disconnect 事件

**风险信号 / Risk signals：**
- 解析器直接使用数据而不检查 CRC
- 没有 sequence gap 计数器
- 解析失败时调用 `memset` 清空整个 ringbuffer
- 找不到 timeout 检测逻辑

### 5. NanoEdge AI 集成 / NanoEdge AI Integration

**对照 `references/nanoedge-ai.md` 检查 / Check against nanoedge-ai.md：**
- `neai_classification` 只能在独立线程（`ai_infer` thread）中调用，不能在 ISR 或其他线程中调用
- 工具链 FPU 设置必须与 libneai.a 的编译目标一致（Cortex-M4，`-mfpu=fpv4-sp-d16 -mfloat-abi=hard`）
- 推理输入的通道顺序必须与训练数据的 CSV 列顺序完全一致（flex[0-4], pressure[0-1], accel[3], gyro[3]）
- 单次分类结果不能直接触发鼠标动作，必须经过：投票（voting）→ 置信度阈值 → 迟滞（hysteresis）→ 冷却（cooldown）
- 必须包含 idle 和 invalid/noise 类，分类器不能被迫对每帧输出动作

**风险信号 / Risk signals：**
- `neai_classification` 直接返回值赋给 `gesture_action` 并立即发送 HID 报告
- `stable_count`、`confidence_threshold`、`cooldown` 任一缺失
- 推理输入数组构造时通道顺序与 CSV 不一致
- 没有 idle/invalid 类处理分支

### 6. USB HID 一致性 / USB HID Consistency

**对照 `references/usb-hid.md` 检查 / Check against usb-hid.md：**
- HID 报告描述符中定义的字段顺序、大小、数量必须与 `hid_mouse_report_t` 结构体完全一致
- USB suspend 和 disconnect 时必须触发 release-all
- 开发期 HID+CDC composite 模式下，CDC 枚举失败不能阻断 HID 功能
- HID 报告发送频率必须有速率限制（rate-limit），不能在每次 gesture FSM 输出时无节制发送

**风险信号 / Risk signals：**
- 描述符中 button 数量与报告结构体中 `uint8_t buttons` 的 bit 数不一致
- USB 回调中没有 suspend/disconnect 处理
- `hid_mouse` 线程没有 `rt_thread_mdelay` 或等效速率限制

### 7. 代码规范 / Code Style

**对照项目约定检查 / Check against project conventions：**
- 结构体类型使用 `_t` 后缀（`glove_packet_t`、`hid_mouse_report_t`）
- 文件命名前缀：应用层 `app_`，驱动层 `drv_`，组件层按模块名
- 宏定义全大写，无符号常量加 `u` 后缀（`0x4753u`）
- 共享变量在 ISR 与线程间访问时必须标记 `volatile`
- Keil MDK 工程文件（`.uvprojx`）内的路径和源文件编码兼容 GB18030
- C99 标准，不使用 C++ 特性（除非项目已有 C++ 文件）

**风险信号 / Risk signals：**
- 结构体没有 `_t` 后缀
- ISR 与线程共享的标志变量缺少 `volatile`
- 新增文件命名不遵循 `app_` / `drv_` 前缀约定
- 魔数（magic number）直接写在代码里而非定义为宏

---

## 报告输出模板 / Report Template

输出报告时严格遵循以下格式：

```
═══════════════════════════════════════════════════════════
  嵌入式固件代码审查报告 / Embedded Firmware Review Report
  项目 / Project: STM32F407 RT-Thread Gesture HID Mouse
═══════════════════════════════════════════════════════════

## 变更摘要 / Change Summary
- 涉及文件 / Files affected: <列出文件>
- 涉及模块 / Modules affected: <列出模块>

---

## 问题列表 / Findings

### [CRITICAL] <简短标题 / Short title>
- 文件 / File: `path/to/file.c:行号`
- 中文说明：<具体描述问题是什么，为什么是风险>
- English: <specific description of the issue and why it is a risk>
- 建议 / Fix: <一句话修改方向>

### [WARNING] <简短标题 / Short title>
- 文件 / File: `path/to/file.c:行号`
- 中文说明：<...>
- English: <...>
- 建议 / Fix: <...>

### [HINT] <简短标题 / Short title>
- 文件 / File: `path/to/file.c:行号`
- 中文说明：<...>
- English: <...>
- 建议 / Fix: <...>

---

## 通过项 / Passed Checks
- ✓ <通过的检查点>

---

## 改进清单 / Action Items
1. [ ] <文件或模块>：<一句话描述需要做什么>
2. [ ] ...

---

审查说明 / Note: 本报告为静态审查，需结合构建输出、replay 测试和硬件验证确认。
This report is a static review. Confirm findings with build output, replay tests, and hardware validation.
═══════════════════════════════════════════════════════════
```

---

## 与其他 Skill 的协作 / Collaboration with Other Skills

- 若审查中发现**架构边界违反**（如 relay 固件直接持有传感器驱动、glove 固件包含 USB HID）→ 建议用户加载 `stm32f407-rtthread-gesture-hid` skill 获取架构规范
- 若审查中发现 **Keil MDK 工程文件**（`.uvprojx` / `.uvoptx`）相关问题 → 建议用户加载 `keil-mdk` skill
- 若审查发现问题需要立即修复 → 卸载本 skill，切换到开发模式处理后再重新审查

If architecture boundary violations are found, suggest loading `stm32f407-rtthread-gesture-hid` skill.
If Keil MDK project file issues are found, suggest loading `keil-mdk` skill.
If fixes are needed immediately, unload this skill, fix in dev mode, then re-review.

---

## 审查边界说明 / Review Scope Limits

本 skill **不做**以下事情：

This skill does **not**:

- 不修改任何代码（只输出报告）
- 不生成新的实现代码
- 不替代硬件验证和构建测试
- 不审查 `.skill-build/` 目录下的 skill 定义文件本身

This skill does not modify code, generate implementations, replace hardware validation, or review skill definition files under `.skill-build/`.
