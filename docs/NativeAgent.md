# Native Agent

Sigil-Enhanced 内置的 **Native Agent** 是当前打开书籍的 EPUB 助手。它理解这本书的结构、资源、样式、字体、Spine、目录和元数据，可以用自然语言查询、规划，并在你批准后做可撤销的修改。

在对话中指定目标语言和范围，就能翻译当前书籍。默认双语对照，进度在 Agent 面板的后台任务卡显示。[内置翻译使用说明](BuiltinTranslation.md)

它不是编程 Agent，也不会操作整台电脑。它不调用 MCP。需要 typed 工具表达不了的统计逻辑时，可以用只读 `python.inspect`；需要编辑时用 `python.run`。两者把 Python **snippet** 交给 Live Python v2，绑定 `plugin`（`plugin.book` / `plugin.editor`）访问当前内存 Book。这不是一份插件包，也不是旧插件那种 ZIP 快照。

## 打开方式

在主窗口 **查看** 菜单中打开 **Agent** 停靠栏（与 Book Browser、Preview 同类）。停靠栏包含：

- 模式：**Ask** / **Plan** / **Edit** / **Auto**
- 当前模型（只读，来自偏好设置）
- 提供商状态：配置是否完整、安全的 endpoint 主机，以及最近一次真实请求结果、耗时和时间
- 当前书籍状态：EPUB 文件名、元数据标题、资源数、Saved / Unsaved、书籍会话短 ID 和 Agent revision
- 上下文芯片：选区、当前文件、Book Browser 选中文件、全书（互斥，范围会显示在状态行）
- 输入框：**Enter 发送**，Shift+Enter 换行
- **Stop**（会立刻中止正在等待的 HTTP，不只在收到首包之后）、**New Session**
- **Retry**：仅在可以安全重跑的首个 Provider 请求失败后启用
- 纯文本提交卡上的 **Restore this task**：在后续目标内容未改变时恢复该次提交
- 默认折叠的 **Technical details**：完整会话/整轮运行/请求/书籍 ID、两级耗时、token
  用量、模型步骤与工具调用上限、请求历史与工具目录预算、revision、模式与冻结范围
- **Export**：导出当前对话（Markdown）或完整调试日志（JSON，已脱敏）
- 事件卡片：每一轮独立的用户 / 折叠 Thinking / 回答；工具卡片会更新运行状态；原生计划按资源展示可检查差异；批准带影响与计划绑定；预览按变更类型列出暂存内容；提交和回滚显示独立结果；错误

Thinking（模型的 `reasoning_content`）不是给用户看的最终答案；答案只在 Answer 卡片里。新的一轮不会覆盖上一轮的回答。

## 当前书籍与上下文范围

会话任务与记忆只进入每次请求末尾的动态上下文。没有显式附加选区时，当前文本编辑器会提供资源 ID、书内路径、光标行和附近的源码片段（光标两侧各最多 10 行、400 个 UTF-16 单元）。这些内容会随请求发送给所选模型。上下文预算使用连接配置中的模型窗口，未知时沿用默认值。

当前书籍状态直接读取这个 MainWindow 的内存 Book，不扫描磁盘副本。正文编辑使 Book
变脏、保存清除 modified 状态、资源增删移动、另存为、切换标签或 Agent commit 后都会
刷新。文件名与 `dc:title` 同时显示，便于在多窗口里确认目标；资源数来自当前 Book。
`Book session` 是每次把工作区绑定到一本书时生成的不透明 ID；状态行显示前 8 位，完整值
保存在上下文事件和 `book.summary` 中。`Agent rev` 是该书籍会话内的协议修订号，不等同于
Saved / Unsaved，三者分开显示。

上下文芯片是互斥任务范围，含义如下：

- **Selection**：编辑器存在非空选区时自动启用，显示 `start–end`。发送时用
  `resource_id:start-end` 记录 UTF-16 code-unit 范围，并从当前内存资源读取该范围的
  精确源码；Ruby 和内部标签不会退化成纯文本。单次自动附加最多 4096 code units，
  超出时明确标为截断，模型必须再用 `resource.read_fragment` 读取剩余范围。
- **File**：附加当前资源的有界开头片段。
- **Selected files**：读取 Book Browser 当前选中的一个或多个资源，保持浏览器顺序并
  去重。自动上下文最多附加 60 份资源片段；更多资源不会静默吞掉，而会报告省略数量，
  模型可按需用 `resource.read_fragment` 继续读取。
- **Whole book**：附加全书资源表和最多两个 Spine 正文开头样本；这是显式的全书范围，
  不再与当前文件默认叠加。

有非空编辑器选区时默认采用 Selection，否则默认 Current file；两者均不可用时才依次
采用 Selected files 或 Whole book。用户手动选择的有效范围会保持，不因光标或 Book
Browser 选择刷新而跳走；若该范围消失才按上述规则回退。File、Selected files 和
Selection 均不会暗中附加全书资源表或 Spine 样本。书籍的最小身份摘要始终保留，用来
确认工具目标。每个窗口有自己的 AgentDock、Book 和 workspace；范围不会跨窗口读取。

### 运行与书籍会话绑定

发送时，Runner 会冻结当时的完整 `book_session_id`。每次模型响应后、每个工具开始前和
结束后都会复核；若工作区已绑定到另一本书，旧响应以 **Book target changed** 失败，
不会把旧计划或工具调用重定向到新书。换书的正常 UI 路径还会主动以 `book_changed`
原因取消请求，并清除旧书的未提交暂存事务。

运行期间 **New Session** 和模式选择会锁定。即使重入代码直接请求 New Session，也只会
先取消，等旧 Runner 完全返回后再清空会话和重建工具；不会在旧调用中途重置取消标记。
偏好设置中的 Provider / 模型变更同样延后到本轮退栈后应用，避免替换仍在执行的对象。
Controller 也会拒绝运行中的 workspace 替换和递归发送，避免非 UI 调用绕过控件锁定。

若在请求或审批期间关闭窗口，第一次关闭只发出 `window_closing` 取消并保持窗口对象存活；
Runner 返回后才重新关闭窗口。状态卡会区分用户 Stop、换书、关闭窗口和防御性目标不匹配。

## 运行中的取样

当 Agent 需要正文样本、书内文件、本地路径或业务答复时，Dock 会显示请求卡片。
模型在当前工具调用处等待。确认或取消请求后，同一轮对话继续。

- **正文样本**可在 Code View 跨章节逐段添加。每段最多 4096 个 UTF-16 单元，可附标签。
  确认前会核对资源路径、版本和原文。样本失效时，可移除该段再重新框选。
- **书内文件**从 Book Browser 的当前选择获取。选择资源分组会展开该分组的成员，
  返回实际书内路径和媒体类型。分组名表示 Book Browser 的逻辑分类。
- **本地路径**通过文件选择器取得，可选单文件、多文件、目录或输出文件路径。
  返回选定目标的路径和文件元数据。目录枚举和外部文件内容读取由后续处理负责。
- **业务答复**可填写短文本或从给定选项中单选。

确认后的样本带有 `selection_id`，可用 `interaction.context.get` 按零基索引读取，
并用 `next_offset_utf16` 分页读取精确 XHTML。样本快照属于当前 Agent 会话和书籍会话。
工具的 `visible_text_preview` 是从所选源码片段生成的纯文本预览，源码坐标以 Code View 为准。

**取消请求**会将取消结果交回 Agent。**停止**、**新会话**、切换书籍或关闭窗口会终止
待处理请求。等待时间单独记录。需要先提交或回滚打开的 Agent 书籍事务，才能等待用户。
交互请求和样本快照保存在当前进程的会话历史中。

## 提供商配置与最近请求状态

提供商状态行只显示提供商、模型和 endpoint 的主机名（自定义端口会保留）。URL 中的
用户名、密码、路径和查询参数不会进入状态行，API Key 也不会显示。状态语义如下：

- **Setup required**：缺少或无法识别 endpoint、API Key 或模型。此时没有尝试网络连接。
- **Configured · not tested**：必需设置已填写，**不表示服务器可连接或凭据有效**。
- **Chat tested successfully · 时间**：这组已保存的 provider、endpoint、API Key 和模型曾经
  通过独立 Chat Completions 测试；这是历史结果，不是实时在线指示。
- **Contacting provider…**：已经发出一轮真实模型请求。
- **Last request succeeded / failed / cancelled**：只由该轮请求的完成、失败或取消事件
  更新；工具调用型响应也会产生明确的模型请求完成事件。终态同时显示该次
  `provider.stream()` 的耗时和完成时间，不把整个多步骤 Agent 任务时长冒充网络耗时。

每次正式流式请求还在本地单调时钟上记录两段响应延迟：**first byte** 是收到首个非空
响应正文时的时间，**first model event** 是解码出首个有意义的 reasoning、content、
tool call 或 finish reason 时的时间。SSE 注释/心跳可以让 first byte 更早，但不会被当作
模型事件；因此后者是“首个可用模型事件”，并不承诺等同于首个文本 token。两者都从实际
`provider.stream()` 发请求前起算，不是整轮 Agent 时长，也没有推断 DNS/TLS 等子阶段。
超时、取消或错误发生前没有观测到对应边界时，界面明确显示 **Not observed**。

偏好设置中的 **Request token usage when supported** 默认开启。正式流式请求会加入
`stream_options.include_usage=true`；若兼容端点拒绝这个可选字段，可关闭该项。服务端
返回 usage 时，最近请求的 Technical details 显示输入、输出、总计以及可用的缓存输入/
推理 token，并把同一组整数写入 `model_request_completed` 调试事件。这里绝不按字符数
估算 token；服务端未返回时明确显示 **not reported by provider**，关闭开关时显示
**not requested**，两者都不会显示成 0。

整轮结束时还会汇总该轮所有模型请求。全部请求都报告 usage 时显示完整合计；只有部分
请求报告时明确写出 **N of M requests reported**，显示的只是这 N 次请求的精确和，不冒充
完整总量。缓存输入和推理明细只有在所有已报告请求都提供对应字段时才汇总；缺字段不会
按 0 补齐。失败或取消中的未完成请求计入请求数，但保持未报告。

失败状态把 401、403、404、408、429、5xx 和常见网络错误整理为简短说明，完整的
提供商错误仍显示在 Error 卡片。若服务端在错误正文或 HTTP trace 中回显当前 API Key，
提供商边界会先替换成 `[redacted]`，导出时还会再次脱敏。**Refresh models** 的成功只
证明模型列表请求成功，不证明 Chat Completions 可用。模型刷新也在线程池中执行，最多等待
30 秒；刷新与连接测试互斥，运行期间连接字段被冻结，关闭设置页会取消请求。目录接口的
错误正文若回显当前 API Key，同样会先脱敏再显示。

偏好设置提供独立的 **Test Chat Completions**。它先在本地校验 URL、API Key 和模型，
再向当前表单中的 endpoint 发送一条流式小请求：不含书籍内容、不含 tools、关闭 thinking，
不发送可选的 usage 请求，并把输出限制为最多 8 token、等待限制为 15 秒。提供商仍可能
按这条请求计费。设置页会
显示冻结的安全主机名、模型、HTTP 结果和耗时；401 等服务端错误继续执行密钥脱敏，超时
明确显示失败，不会把中止误报成成功。修改 URL、API Key 或模型后，旧结果立即标为
“当前设置未测试”。测试运行期间不会提前保存表单；关闭偏好设置时，成功结果才与当前
配置一起保存。网络探测在线程池中执行，设置窗口和主事件循环不会被嵌套网络循环占用；
关闭设置页会通过线程安全标记取消仍在等待的探测，完成回调不会访问已销毁控件。

连接测试不进入书籍 Agent 会话，也不伪造 Dock 的最近请求状态。Dock 的
**Last request succeeded / failed / cancelled** 仍只代表一次真实的书籍 Agent 请求；
尚无真实书籍请求时，Dock 可以显示同一组已保存配置上次通过连接测试的时间。证明只保存
成功时间与配置的 SHA-256 指纹，不复制 API Key；provider、规范化后的 Chat URL、API Key
或模型任一不匹配都会自动失效。重新测试失败同样会清除待保存的成功证明。

**Technical details** 默认折叠，展开后显示完整 Agent session ID、当前 book session ID、
最近一次 run ID 和 request ID。**Whole run** 从进入上下文准备开始，覆盖本轮所有模型请求、
审批等待、工具调用和失败/取消时的暂存回滚；终态显示总耗时、模型请求数、工具调用数和
完成时间。独立的 **Duration** 仍只表示最近一次 `provider.stream()`，不会冒充整轮时间。
**Response latency** 独立显示最近一次请求的 first byte 与 first model event，未观测字段
不会用 0 补齐。详情还显示请求绑定的 book session/revision、步骤、模式、模型、终态、
发送时冻结的 scope handles、当前模型步骤/工具调用用量与上限、最近请求 token 用量和带覆盖率
的整轮 token 汇总。这里只有安全的 endpoint 主机，不显示 API Key、URL 路径、查询参数或
响应正文。

### 单次运行模型步骤上限

在 **偏好设置 → Native Agent** 中，**Maximum model steps per run** 限制一轮任务最多发送
多少次正式模型请求，默认 **24**，可设范围为 **1–64**。一次模型步骤就是一次 Provider
请求；模型调用工具后，为读取工具结果而继续发送的请求也计入。限制不会截断正在进行的
HTTP 响应或工具调用，而是在准备发送下一次模型请求前停止本轮，因此设为 N 时最多实际
发送 N 次请求。

达到上限会以 `MAX_MODEL_STEPS_EXCEEDED` 失败，并自动回滚当时仍开放的暂存事务，避免一个
持续索取工具的模型无界运行。此前已经 commit、标为 **Applied** 的变更不会被这个回滚悄悄
撤销，仍须按 Applied 卡片所列的恢复边界处理。这与 **Stop** 的用户主动取消原因不同，但
两者都只回滚尚未提交的暂存工作。

每个运行状态调试事件都带本轮 `max_model_steps`，终态还带实际 `model_steps`；错误事件同时
记录两者。展开 **Technical details**，运行中可看到本轮上限，结束后可看到“已用/上限”，
无需等到触发错误才确认当前安全预算。

### 单次运行工具调用上限

**Maximum tool calls per run** 限制一轮中模型提出并获准进入执行阶段的累计工具调用数，
默认 **128**，可设范围为 **1–512**。它与模型步骤上限独立：一次模型响应可以同时提出多个
工具调用，而模型读取这些结果的下一次请求又会消耗一个模型步骤。每次请求的系统提示会告知
模型剩余额度，避免较低的自定义上限成为隐藏约束。

Runner 在执行每个模型返回的工具批次之前检查整批大小。若“此前已用 + 本批申请”会超限，
则本批 **一个也不执行**，并以 `MAX_TOOL_CALLS_EXCEEDED` 结束；被拒绝的 assistant tool-call
批次也不会写进后续请求历史，从而不留下缺少对应 tool result 的协议消息。此前已开放的暂存
事务会回滚，已经 Applied 的提交仍不会自动撤销。

`model_request_started` 记录该请求开始时的已用、剩余和上限；超限错误另记录本批申请数，
运行终态保留实际获准的工具调用数。**Technical details** 在运行中显示上限，结束后显示
实际用量/上限。这里限制的是工具调用数量，不限制单个工具结果大小或一个工具内部处理的
资源数。

### 请求历史预算

偏好设置中的 **Previous-turn history budget** 仅保留旧设置值，控件已禁用。正常请求保留先前轮次，
以便复用模型缓存。单条工具结果的模型可见部分最多 8 KiB，超出时保留首尾和截断提示。
该限制不影响本地事件记录。长任务接近模型窗口时，Agent 会保留用户消息和最近的完整工具交换，
将较早的交换整理为固定摘要。具体触发条件和失败处理见[长任务压缩与重复错误](#长任务压缩与重复错误)。

正式对话请求的 `model_request_started` 事件通过 `history_context` 记录历史大小、
前缀复用与摘要状态，通过 `tool_context` 记录已启用的工具组、工具数量与定义字节数。
单独的摘要请求标记为 `purpose: compaction`。

**Retry** 不是底层 HTTP 自动重试。它会作为新一轮，重新发送用户上次实际提交的文本和
同一组 scope handles，并重新组装当前内存内容。仅当首个模型请求失败、当前仍是同一
book session 且没有活动运行时启用；换书或 New Session 后失效。第二步及更晚的请求失败
意味着本轮可能已经执行过工具，因此 Retry 明确禁用，防止重复提交已有操作。

## 模式

| 模式 | 能做什么 |
|---|---|
| **Ask** | 只读。可摘要、搜索、读片段、列字体、校验，或用 `python.inspect` 做只读统计。不能改书。 |
| **Plan** | 可以 `transaction.begin`、暂存 create/copy/rename/patch/CSS/metadata，并 `preview`。不能 `commit` / `restore` / `python.run`。活书保持不变。 |
| **Edit** | 可通过工具改书。可逆编辑默认要你点 **Approve**。提交结果会说明保存、校验和可用的恢复边界。 |
| **Auto** | 与 Edit 相同的写入工具，但默认全部允许，不再弹出 Approve。 |

每次模型请求只发送当前模式的权限策略允许调用的工具 schema。Ask 隐藏所有会改 Book 的工具；
Plan 保留只读、transaction begin/preview/rollback 和可暂存预览的工具，但不发送 commit、
checkpoint create/restore、`python.run` 及其他不能预览的写工具。

面板先提供核心工具，根据任务与 Skill 自动展开相关领域。模型可用 `tools.enable_group(name)` 挂载
proof、paragraphs、toc、translation、plugin、preflight、typeset、layout、structure 或 python，
或用 `skill.load(name)` 加载可用技能。下一次请求刷新前缀，随后继续复用。短追问沿用最近三条用户消息中最近一次明确指定的领域或技能，
新建会话清空。调试信息用 `deferred_tools` 区分尚未展开的工具，用 `hidden_tools` 记录权限拒绝。
过滤直接调用 Runner 随后用于执行工具的同一个 `PermissionPolicy`，避免请求目录和实际权限
各写一套规则。

按需加载只影响模型看到的目录。Runner 对模型返回的每个调用重新查找工具并检查当前权限。
已注册且有权限的工具即使尚未展开也可以执行，未知或无权限的调用会被拒绝。
Debug JSON 记录完整、已展开、待展开和因权限隐藏的工具数量。定义大小按紧凑 JSON 数组的字节数计算，
不包括消息正文和 HTTP 包装，不能直接折算为 token 或费用。

### Skill 元数据与路由

内置 Skill 是声明式工作说明，不执行脚本，不授予工具权限。加载时支持以下元数据
（示例不是新增的内置 Skill）：

```yaml
---
name: basic-diagnostics
version: 1
description: >
  Inspect local EPUB diagnostics without modifying the current book.
triggers: [基础检查, basic diagnostics]
requires_capabilities: [book.check, book.validate]
allowed-tools: [book.check, book.validate, font.inventory]
requires_book: true
auto_trigger: true
---
```

- `version` 当前只支持 `1`，省略时为 `1`；旧 `metadata.sigil.skill-version` 仍兼容。
- `requires_capabilities` 声明必需能力；`allowed-tools` 保留配方的工具清单，不能添加权限。
- `requires_book` 默认 false，兼容旧 `metadata.sigil.requires-book`。
- `triggers` 声明自动触发词；英文词按边界匹配。旧三项 Skill 无此字段时仍有兼容路由。
- `auto_trigger` 默认 true；false 仅关闭自动注入，仍可按准确 Skill 名称显式选择。

解析支持普通/带引号标量、折叠或字面文本块、行内及逐行字符串列表，以及旧 `metadata`
标量映射；接受 CRLF/BOM。双引号值使用 JSON 字符串转义。这不是完整 YAML 解析器，
不支持锚点、别名或任意嵌套对象。重复字段、畸形工具列表等会产生 `invalid_metadata`
诊断，不注入该配方；未知策略字段不参与授权。研究提案中的 `default_mode`、`may_write`、
`scope`、`output_schema` 尚未实现为执行约束。

目录与正文只使用实际注册且当前 `PermissionPolicy` 允许的声明能力。
缺少任一 `requires_capabilities` 或 `allowed-tools` 项、版本不支持、缺少所需 Book 时，
整个配方不可用；不会让模型尝试不存在的工具。当前采用完整配方的保守过滤，因此
Ask/Plan 也会隐藏需要 commit 的编辑 Skill；模式本身已有的读取、计划与暂存工具仍可用。
这里过滤的是 Skill 目录与正文，不是全局系统提示中的全部静态工具说明。

用户文本显式提到准确 Skill 名称时，只选择这些名称，不再附加其他关键词命中的配方。
同名 Skill 按现有搜索顺序首次加载优先，后来的文件不能替换已经加载的内置 Skill。
Skill 正文不是安全边界，实际执行仍经过注册表、权限、审批和宿主校验。

Debug JSON 的 `model_request_started.tool_context.skills` 包含 `loaded_count`、
`available_count` 和 `decisions`。每项记录名称、版本、来源、状态与原因；命中时有
`explicit_name` 或准确触发词，不可用时有缺失能力或元数据错误。
本轮审计与测试记录见 [Agent 能力审计](AgentCapabilityAudit_2026-09-30.md)。

| 内置 Skill | 用途 |
| --- | --- |
| `book-structure` | 拆章、合章、正则处理、Spine 与目录 |
| `ln-template-typeset` | 轻小说模板灌稿和预检，提示检查图片替代文字和空闲占位页 |
| `paragraph-normalization` | 通过原生计划将 DIV 转成 P |
| `release-preflight` | 只读发行前检查，Ask 模式可用，明确报告未运行的 EPUBCheck 或 Ace |
| `book-translation` | 试译、批量翻译、校正、术语表和进度恢复 |
| `plugin-engineering` | 创建插件工程、编辑、预检、测试和部署 |

**Stop** 会取消当前轮次，并回滚尚未提交的暂存事务。已经 commit 的步骤不会被
`transaction.rollback` 撤销，结果仍标为 Applied；纯文本提交可使用该 Applied 卡上的
任务恢复按钮，其他提交只能使用卡片所列的宿主恢复方式。

## 原生计划审阅

`paragraphs.plan` 或 `toc.plan_transform` 成功后，Runner 会在普通工具结果之外发布独立的
`plan_created`，并在对话中展开一张 **Review paragraph plan** 或 **Review TOC plan**：

- 段落卡按文件列出可处理/跳过/失败数、转换数、受保护项、CSS/OPF/资源范围，以及工具
  生成的受限 before/after 源码片段。片段强制按纯文本显示，`<div>` / `<p>` 不会被界面
  当作 HTML 渲染。
- TOC 卡列出受影响与重新归属的节点、label/target、父节点和深度前后值，并明确先序是否
  保留、是否修改 XHTML 标题层级；工具截断变化列表时卡片也会明确提示。
- 卡片明确说明活书未改变、局部校验结果和完整 EPUBCheck 是否运行。每个计划最多为前 8
  个唯一目标提供 **Open…** 按钮；它打开当前 Book 中的对应资源，现有 Preview 随编辑标签
  更新。按钮绑定生成计划时的完整 book session，换书立即禁用，MainWindow 跳转前还会
  再核对一次；TOC fragment 会去除，URL 编码路径会按 EPUB 路径规则解码。
- 段落资源旁的 **Compare…** 会把计划携带的 before/after 源码片段放进只读双栏；TOC 的
  **Compare hierarchy…** 则分栏显示每项变换前后的 parent/depth。两栏使用固定宽度字体、
  不自动折行并同步滚动。对话框继承计划 ID、digest、revision 与 book session，换书或重置
  transcript 时立即关闭；片段本身有工具侧上限，界面另有每栏 8 KiB 防御上限并明确提示省略。
- Edit 模式中，`paragraphs.apply` / `toc.apply_transform` 的批准卡会把参数中的 plan ID、
  digest、expected revision 与本会话已展示的计划及当前 book session 逐项匹配。任一项不符
  时 **Approve** 禁用，**Deny** 保持可用；工具层仍会再次执行原有的计划重验。普通
  `transaction.commit` 批准不受这条专用门影响。Auto 模式没有人工批准，但工具层绑定校验
  仍然有效。
- 匹配的段落 apply 批准卡会按 XHTML 显示独立操作组，默认全选，也可 **Select all**、
  **Clear** 或逐项取消；至少保留一项才能批准。批准只把勾选资源作为受限参数覆盖传给
  `paragraphs.apply`，plan ID/digest/revision 不允许由界面覆盖，未勾选 XHTML 不进入该次
  暂存事务。TOC 的父子关系变化可能互相依赖，因此仍明确显示为一个不可拆分的操作组。

这推进了宿主计划审阅，但还不是通用可编辑计划表：只有原生段落计划按 XHTML 声明为独立
的组可在批准时选择；TOC 和其他事务不会被界面武断拆分。双栏只比较计划自带的受限片段/
层级清单，不是重新读取活书得到的整文件统一 diff。要改变转换选项、加入原计划外的资源，
或重新审阅已变化的文件，仍须重新调用 `paragraphs.analyze` / `paragraphs.plan` 生成绑定。

## 预览、提交与恢复状态

- **Preview** 首行明确当前 Book 未改变，并分别列出文本、新增、重命名、删除、元数据、
  阅读顺序和 TOC 层级变更。预览事件同时记录 `applied_to_book=false`、
  `save_status=not_applied` 和完整 EPUBCheck 未运行。
- **Applied** 表示事务已写入当前内存 Book，不表示 EPUB 文件已保存。卡片和会话事件会
  显示资源成功/失败数、metadata/spine/TOC 结构操作成功/失败数、应用操作数、Book revision、
  `save_status=not_saved`，并明确完整 EPUBCheck 未运行。资源按提交前 Preview 中的唯一 ID
  统计；新增、删除和重命名仍算资源，结构类别不混进资源数。
- 实际执行的 `transaction.commit` 若失败，工具卡会展开为 **Apply failed**：首行明确未应用
  到当前 Book，并显示 0 个资源成功和该原子批次中未能应用的资源数。revision/源码冲突时
  `transaction_state=staged`，卡片说明暂存仍可审阅、重试或回滚；写入中途失败并完成整批
  回滚时则说明没有残留部分修改。若提交前范围本身无法读取，会明确显示资源结果不可用，
  不用 0 冒充已核对的数量。
- **Staged changes discarded** 只表示提交前暂存事务已丢弃，活书没有被该事务修改。
- 仅修改既有文本资源、且不含新增、删除、重命名、metadata、Spine 或 TOC 结构变更的
  commit，会在写入前自动保存受影响资源的原文，写入后封存同一批资源的精确文本与路径。
  Applied 卡会显示受保护的资源数和 **Restore this task**。
- 点击恢复时会先检查完整 `book_session_id`，并一次性比较每个受影响资源的当前路径和
  文本。若任务之后其中任一资源被人工或其他任务修改，恢复以
  `TASK_RESTORE_CONFLICT` 拒绝，**任何资源都不会先被改回**；未受该任务影响的后续编辑
  不参与恢复，也不会被覆盖。处理冲突并使目标内容回到该任务提交后的状态后可以重试。
- 成功恢复只改回该任务涉及的文本资源，使用宿主的 undoable text edit，Book revision
  递增且 EPUB 重新处于未保存状态；同一恢复点只能成功使用一次。运行中、存在未提交
  事务或已经切换书籍时不会恢复。
- 含书籍结构变更的 commit 会明确显示未创建任务恢复点，继续只在可用处依赖 Sigil Undo
  或提交前另行建立的宿主 Checkpoint。任务恢复点只存在于当前打开书籍的内存会话，不能
  代替保存、完整 EPUBCheck、进程崩溃恢复或整包结构快照。自动任务恢复点不能通过模型的
  普通 `checkpoint.restore` 绕过上述冲突检查。

因此，Agent 回答“完成”不能替代用户保存 EPUB，也不能替代完整 EPUBCheck。会话的
Conversation Markdown 导出保留同样的 Plan review / Preview / Applied / Rollback 状态边界。
段落计划导出还会说明可独立选择的 XHTML 组数；计划导出保留可读的资源、源码片段和 TOC
结构摘要，不重复输出 plan/digest。事务成功/失败也只输出一份可读资源结果，不重复原始
completion JSON；完整绑定、`resource_outcomes` 和实际批准的 `selected_resource_ids` 仍可
在脱敏 Debug JSON 的对应事件中审计。模型最终回答被要求复述这些精确结果，不能从旧的
`applied_changes` 操作数推测资源数。

## 工具（模型不能直接写 EPUB ZIP）

只读：`book.summary`、`book.resources`、`book.spine`、`book.toc`、`book.metadata`、`metadata.read_fragment`、`book.search`、`book.search_regex`、`proof.audit` / `proof.settings` / `proof.plan`、`book.check`、`preflight.profiles` / `preflight.run` / `preflight.issues`、`structure.inspect`、`resource.read_fragment`、`style.stylesheets`、`font.inventory`、`book.validate`、`python.inspect`、`manuscript.parse`、`paragraphs.analyze` / `paragraphs.plan`、`toc.inspect_hierarchy` / `toc.plan_transform`、`session.recall` / `session.tasks`。

### 出版预检（`preflight.*`）

`preflight.run` 对当前书做只读发行前检查，读取的是活书加当前暂存事务的工作文本，因此
未保存和已暂存的修改都会参与检查；它不导出、不保存，也不打开事务。结果包含 `run_id`、
绑定会话/revision/全部工作文本的 `snapshot_digest`、`includes_staged_changes`、按严重度和
规则的计数，以及第一页问题。用 `preflight.issues` 以同一 `run_id` 沿 `next_offset` 翻页，
可按 `severity` 或 `rule_id` 过滤（默认 50 条，最多 200 条）。书或暂存内容变化后旧 run 返回
`PREFLIGHT_STALE`，新的 run 会使旧 `run_id` 作废。

`preflight.profiles` 列出版本化 profile：默认 `release-basic`（下列全部规则）、`epub-core`
（结构与链接）和 `a11y-basic`（语言、alt、标题）。本地规则为：Spine 为空或失效、XHTML 非
良构（该文件其余检查不执行）、EPUB 3 中未声明的命名实体、内部链接/资源目标缺失、仅大小写
不同的路径、片段 ID 缺失（含同文件锚点与 TOC 片段）、CSS `url()`/`@import` 缺失、TOC 目标
缺失、manifest href 缺失、EPUB 3 缺 nav、`dc:title`/`dc:identifier`/`dc:language` 缺失、Spine
文档缺 `lang`/`xml:lang` 或与 `dc:language` 主语言不同、`<img>` 缺 alt 或 alt 只是文件名、
标题层级跳级，以及没有任何 XHTML/CSS/导航/封面元数据引用的图片、字体和 CSS。显式
`alt=""` 视为装饰图，不报缺失；外部 URL 和 `data:` 不按书内路径解析。

每条问题带稳定 `issue_id`、`fingerprint`、`rule_id`、`severity`（error/warning/info）、
`book_path`、1-based `line`（包级问题无行号）、有界 `evidence`、`fix_kind`（`mechanical` 或
`manual`）和 `manual_required`，按严重度和位置排序。`validation_status.local` 为
`errors_found`、`passed_with_findings` 或 `passed`；`epubcheck` 与 `ace` 在没有适配器时固定为
`not_run` 并给出原因，`human_review` 为 `pending`，`saved_epub_checked=false`。本地规则不是
EPUBCheck、Ace 或可访问性认证；Agent 不能据此宣称书已合规或无障碍。预检本身只报告。

`preflight.apply_fixes` 是审阅式写入工具（Edit 需批准，Plan 可暂存预览，Ask 与 Auto 均不可用，因为其中的 alt 文字是编辑决定）。它只接受
最近一次 run 中 `fix_kind=mechanical` 且带 `fix` 的问题：仅大小写不同的链接路径改为实际大小写（必须在
该行恰好命中一次），以及用 `dc:language` 补 `<html>` 的 `xml:lang`/`lang`。另可传
`image_alts`（图片 book_path → 编辑决定的 alt，`""` 表示装饰图，最长 1000 字），按解析后的
`src` 写入所有引用该图的 `<img>`。需要人工判断的问题返回 `PREFLIGHT_FIX_NOT_MECHANICAL`，未知或
未被引用的图片分别返回 `IMAGE_NOT_FOUND` / `IMAGE_NOT_REFERENCED`，且不会暂存任何改动。工具
在暴露前核对 run 未过期，按资源暂存（必要时自动开启事务），返回每处 before/after，并使该 run
失效；之后仍须读完预览、提交并重新 `preflight.run`。工具不生成 alt 文字。

模板排版、`content.wrap_plain` 和未给 alt 的 `image.insert` 放置的图片一律写 `alt=""`（封面写
“封面”），不再把文件名当替代文字；排版结果的 `alt_review_required` 给出待编辑决定的图片数。

### 结构诊断（`structure.inspect`）

只读工具，按 Spine 顺序为每页给出角色候选：cover、titlepage、toc、illustration、credits、
synopsis、prologue、chapter、epilogue、afterword、body 或 unknown。每页附 `confidence`（high/medium/low）
和逐条 `evidence`：优先使用 `epub:type`（high），其次是首个 h1–h6 或 `<title>` 文字、只含图片的版式
（medium），最后是 TOC 标签和文件名（low）。CSS class 不被当成语义，Ruby 注音不进入标题文字，
全角空格原样保留。每页还返回首个标题文字/层级/行号、对应 TOC 条目、可见字数和图片数。

`differences` 列出：正文页不在 TOC 中（`heading_without_toc`）、正文页没有标题
（`page_without_heading`）、TOC 标签与页内标题不同（忽略空白差异，`toc_label_mismatch`）、TOC
顺序与 Spine 相反、TOC 指向 Spine 外的文档，以及 TOC 目标缺失。`pages` 与 `differences`
共用 offset 分页（默认 100，最多 200）。角色是供编辑确认的候选，不是事实；工具不改书。
结构类问题应先调用它，而不是逐页 `resource.read_fragment`。

`resource.delete` 不改 Nav/NCX（与 Sigil 自身的删除一致）。若要删除的文件仍被 TOC 引用，工具结果会
列出 `toc_references` 并附 `toc_warning`，模型应在同一事务中修正或重建 TOC 后再提交。

`book.summary` 及每轮自动 Book map 中的 title/language/EPUB version 分别最多预览
512/128/64 个 UTF-16 单元，并返回各自的 `*_length` / `*_truncated`。title 或 language 截断时
可用 `book.metadata` / `metadata.read_fragment` 精确补读；异常超长的 EPUB version 只报告预览和
长度，不能猜测。真实 Sigil summary 直接对底层 Spine 路径和解析后的 TOC 条目计数，不再为了
两个标量构造完整 `spine()` / `toc()` JSON；资源类型计数也只获取一次资源列表。

自动 Book map 最多列出 60 个资源时，book path / resource ID 标签最多显示 256 个 UTF-16
单元，kind 最多 64 个；截断标签会写出原始长度。该限制也用于两份自动正文样本、用户附加资源
和选区的标题，但内部仍用完整 ID 调用 `readFragment()`，不会改变读取范围。模型若需要标签的
精确值，应调用分页的 `book.resources` 或 `book.spine`，不能把预览省略号当成真实 ID/path。

用户附加上下文每轮最多自动展开 8 个精确选区（每个仍最多 4,096 个 UTF-16 单元）和 60 个
资源片段（每个 400 个单元）；超出的两类分别计数并提示省略。重复的 `book` handle 只显示一次。
省略不修改用户选择或书籍，后续轮次可缩小范围，或用 `resource.read_fragment` 按需补读。

其中 `book.resources`、`book.spine`、`book.toc` 和 `style.stylesheets` 使用 `offset` / `limit`
分页，返回原数组键以及 `total_count`、实际 `offset` / `limit`、`returned_count`、`has_more`；
尚有下一页时还返回 `next_offset`。前三者默认 100 项、每页最多 200 项；样式表包含每份 CSS
的受限正文片段，默认 12 项、每页最多 50 项。`limit` 超界会夹紧，`offset` 超过结尾会返回
稳定空页。模型在 `has_more=true` 时必须沿 `next_offset` 继续，不能把首页当作完整清单。

`book.metadata` 默认分页 20 项、最多 50 项；每项保留稳定的全局 `index`，name/content 预览
分别最多 256/512 个 UTF-16 单元，并报告原始长度、截断标志和内容 SHA-256。常用 DC 摘要字段
继续以顶层键兼容返回，但同样最多预览 512 个单元；被截断的字段列在
`summary_truncated_fields`。所有页面都带完整有效 metadata 清单的 `metadata_digest`。

需要完整长值时，用对应 `index` 和同一个 `metadata_digest` 调用 `metadata.read_fragment`；每段
默认 2,048、最多 8,192 个 UTF-16 单元，并沿 `continuation` 读取到 `truncated=false`。若元数据
在两次调用间变化，旧摘要会得到 `METADATA_CHANGED`，必须从 `book.metadata` offset 0 重读，
避免旧 index 静默指向另一项。分页与分段发生在工具边界；workspace 目前仍先构造完整 metadata
对象和 entries，摘要计算也会序列化完整有效清单，因此本改动不降低 Book 侧枚举或临时内存。

`resource.read_many` 按顺序读取 1–8 份片段，单项可指定 resource_id、offset 和 length（默认 128，最大 2048）。
返回数组的紧凑 JSON 超过 7400 字节会提示拆批。`resource.patch_batch` 使用一个资源 ID 和同一
expected_resource_revision 校验 1–32 处替换。每项包含 expected_text、text 和可选的 start_line。
全部通过且互不重叠时一次暂存，仍须预览、提交。

`resource.read_fragment` 的 offset 默认/最小为 0，limit 默认 2,048、最小 1、最大 8,192 个
UTF-16 单元，schema 和执行层使用相同边界；绕过 schema 的负 offset、零值或超大 limit 也会
夹紧。结果返回实际 `limit`，只要后面仍有文本就返回精确 `continuation`；必须继续读取直到
`truncated=false`。超过 EOF 的 offset 会规范化为 `total`，形成 offset=end=total 的稳定空尾页。
XHTML/CSS 的 hash、revision 和行号元数据保持不变，图片与字体二进制仍拒绝进入模型上下文。

`font.inventory`、`book.validate` 和 `book.check` 也支持 `offset` / `limit`，默认 100、最多
200。它们一次包含多个数组，因此同一个 offset 分别切取每个数组，并用 `total_counts` /
`returned_counts` 按原数组键报告计数；`has_more` 与 `next_offset` 以最长数组为准。较短数组
可能在后续页为空，这是正常的终止状态，不表示其他数组也已读完。原来的 `embedded_fonts`、
`css_families`、`declared_families`、`issues`、`unused_images` 和 `wellformed` 键保持不变。

`book.search_regex` 默认每页最多返回 40 个命中，`limit` 或兼容字段 `max_matches` 可调但每页
硬上限为 50。`book.search` 默认每页 20 个。两者都返回精确 `total_count`、`has_more`、
`next_cursor`、`query_digest` 和当前书籍 revision；沿同一查询、资源范围和 limit 的
`next_cursor` 继续读取。`count_only=true` 只返回总数。游标绑定书籍内容，修改后返回
`SEARCH_SNAPSHOT_STALE`。无效正则报 `REGEX_INVALID`，零长度匹配报
`ZERO_LENGTH_MATCH`。位置均是 XHTML 源码的 UTF-16 单元。每个正则命中的
`match` 预览最多 240 个 UTF-16 单元，只返回前 8 个捕获组且每组最多 160 个 UTF-16 单元；
完整的资源 ID、offset、匹配 length、line、捕获组总数和已返回捕获组的原始长度仍会保留。
`match_truncated`、`captures_truncated` 和汇总的 `preview_truncated` 明确表示预览是否有删节；
需要核对或修改原文时必须按位置调用 `resource.read_fragment`（超长片段继续分段读取），不能把
搜索预览本身当作补丁来源。`match_limit_reached=true` 表示结果达到本次上限，并不证明后面必然
还有其他命中。

不区分大小写的字面量 `book.search` 每页硬上限同样为 50；查询最长
512 个 UTF-16 单元，超出时返回 `SEARCH_QUERY_TOO_LONG`，应改搜更短的独特片段。每项
`snippet` 最多 240 个 UTF-16 单元，同时保留匹配 offset / length、snippet offset / 原始
length 和 `snippet_truncated`。需要精确原文时也必须改用 `resource.read_fragment`。
每页返回的项数不等于全书总数；沿 `next_cursor` 读完或使用 `count_only` 核对。

`proof.audit` 对 XHTML 可见正文做只读候选扫描，默认规则只报告替换字符、零宽或控制字符，
以及重复的中文逗号和句号；后者属于低确定性风格候选。可按全书、单文件、选区、指定资源
或 Spine 的零基半开范围扫描。扫描跳过 Ruby 注音、导航、脚本、样式和隐藏内容；实体与内联
标签保留到 XHTML 源码的 UTF-16 范围映射。响应给出规则版本、快照、精确总数和每条候选的
源码哈希、前后文及建议。每页最多 50 条，必须沿 `next_cursor` 读完；书籍或源码变化会使旧
游标失效。`style_counts` 汇总所选范围的全角空格、重复感叹号/波浪号、省略号和破折号等
用法，可按单文件范围查看章节分布；这些统计不是错误数。候选数并非错字数，跨标签或
CDATA 候选只能人工处理。

审阅流程是 `proof.audit` → `proof.decide` → `proof.plan` → `proof.apply` →
`transaction.preview` → `transaction.commit` → `book.check`。结构检查通过也不代表语义校对完成。
`proof.decide` 对当前快照中的候选记录接受、忽略
或待定；接受时可改写建议，缺少建议时须给出替换文字，显式空串表示删除。记录保存在本机，
不进入 EPUB；同一书的标识和完整资源哈希匹配时，重开后可恢复，正文变化须重新审阅。
`proof.plan` 一次接收最多 100 条已接受候选，返回有界差异并要求读完所有计划页。
`proof.apply` 校验计划 ID、摘要、书籍 revision 和原文，拒绝重叠修改，只创建独占暂存事务；
随后仍须完整预览再提交。`proof.settings` 可查看本机配置；`proof.configure` 可按整本书或单份
XHTML 设置允许的 `，，` / `。。`、专名或固定短语例外，以及用户指定的异体词对。异体词
只生成低确定性候选，仍须逐条审阅。配置变化会使旧游标和计划失效。配置与审阅决定仅能
在 Edit 模式经审批写入本机；Auto 模式也禁止 `proof.apply`。建议按章规划。当前规则包只有 `default`，
跨标签候选不能自动应用；更广的语言规则仍待后续扩展。

写入（先暂存，再预览，再提交）：`transaction.begin` / `preview` / `commit` / `rollback`、`proof.configure` / `decide` / `apply`、`resource.create` / `copy` / `delete` / `rename` / `replace_text` / `patch_fragment`、`content.replace_body` / `insert` / `wrap` / `replace_regex` / `wrap_plain` / `split` / `merge`、`image.insert`、`spine.set` / `spine.sort`、`style.link`、`toc.generate` / `toc.apply_transform`、`css.update_rules`、`metadata.update`、`content.fill_section`、`content.typeset_from_manuscript`、`paragraphs.apply`、`checkpoint.create` / `list` / `restore`。

`checkpoint.list` 默认分页 20 项、最多 50 项，并使用统一的 `has_more` / `next_offset` 协议。
每项 label 最多预览 256 个 UTF-16 单元；任务恢复点最多列出前 32 个受影响资源 ID，每个 ID
最多 256 个 UTF-16 单元，同时返回完整/已返回计数和截断标志。`checkpoint.create` 也在 schema
和执行层把 label 限制为 256，超限时以 `CHECKPOINT_LABEL_TOO_LONG` 拒绝。目录中的资源列表
没有独立续页，但 restore 只需要完整 `checkpoint_id`。

`manuscript.parse` 对 `toc`、`chapters`、`front_illustrations`、`illustrations`、`images_in_book`、
`resolved_images` 以及 `template.illustrations` / `template.chapters` 使用同一个 offset 分页，默认
40 项、最多 100 项。`total_counts` / `returned_counts` 以这些路径为键，`has_more` 由最长数组
决定；短数组在后续页为空不代表整份解析完成。图片目录按 book path 稳定排序，确保多次续页
不会因哈希遍历换序。章节总数等标量仍为全量；章节正文始终不进入结果。

`transaction.preview` 对 `changes` 与 `removed` 使用同一个 offset 分页，默认 50、最多 100 项，
并返回逐数组的 `total_counts` / `returned_counts`、`has_more` 和 `next_offset`。工具输出先按
resource ID 稳定排列变更、按字典序排列移除项，再为完整有序快照计算 SHA-256
`preview_digest`。提交前必须读完每一页，续页期间不能再暂存修改；所有页的 `transaction_id`
和 `preview_digest` 都必须相同，否则从 offset 0 重新预览。Dock 每次显示本页/总数及下一 offset。
该 digest 是模型与界面的快照一致性证据，并不是代码层的 commit 令牌；commit 仍依赖现有事务
冲突检查。

分页只作用于工具结果、会话和导出。内部 `previewTransaction()` 仍生成完整数组，commit 以及
Runner 的任务恢复范围检查也继续使用完整预览，所以不会因分页漏掉 staged 项；相应地，完整
数组的构造、排序和 digest 序列化成本仍然存在。

立即作用于活书（不走 Agent 暂存事务；Plan 模式禁用）：`python.run`。

会话级（不改书，New Session 会清空）：`session.remember`、`session.task_add`、`session.task_update`。

会话记忆最多 64 条，key 最长 64、value 最长 2,048 个 UTF-16 单元；任务最多 128 项，title
最长 256、note 最长 2,048，status 只接受 `pending` / `in_progress` / `done` / `cancelled`。
容量满后仍可更新已有记忆和任务，继续新增则需 New Session。`session.remember` 与
`session.task_add/update` 只返回刚变更的项和总数，不再随每次写入回显完整状态。

无 key 的 `session.recall` 默认按最近写入顺序分页 16 条、最多 32 条；指定 key 仍可精确读取。
`session.tasks` 按创建顺序默认分页 20 项、最多 50 项。两者都提供 `total_count`、offset、limit、
`returned_count`、`has_more` 和可用时的 `next_offset`。每次模型请求的自动上下文只携带最后
创建的 8 个任务和最后写入的 8 条记忆；task note 与字符串 memory value 在自动上下文中最多
预览 512 个 UTF-16 单元，并明确报告省略或截断。完整项须按 key 或分页工具读取。

长文本必须已经在书里（拖进 Book Browser 的 TXT/HTML）。`content.wrap_plain` 用你提供的 heading/illustration **正则**套标签；`content.split` 按标题拆章；`content.replace_body` 用 `source_resource_id` 搬运整段 body。不要把小说正文贴进 `patch_fragment` / `replace_text`（后两者对模型有大小上限）。

批量套标签用 `content.wrap`，全书查找替换用 `content.replace_regex`（`$1` 捕获组）。图片必须先拖进 Images，再用 `image.insert` 按锚点插入 `<img>`。`book.check` 会分页报告损坏的图片链接、未引用图片和 XHTML 良构性。

`content.insert_after_blocks` 在同一份 XHTML 的多个现有块之后各插入一段新元素（如原文段落下的
`<p class="zh-trans">` 译文、图片块下的图注），一次暂存。每项的 `anchor_text` 必须是从
`read_fragment` 原样复制、以闭合标签结尾的完整元素（否则 `ANCHOR_NOT_BLOCK`，避免译文嵌入段内），
重复锚点用 `start_line` 消歧；锚点不得重叠。每批最多 200 项，单项 html 最多 4 KiB、合计 128 KiB；
须传 `expected_resource_revision`。任一项失败则整批不暂存，错误带 `item_index`。插入内容沿用原块的
缩进，原文块不被修改；仍须预览后提交。在真实双语会话中，253 次逐段 `patch_fragment` 可降为每个文件
一次调用。

`spine.set` 重排阅读顺序；`spine.sort` 按路径字母数字排序；`resource.rename` 可改文件名或换目录（提交时改 href）；`style.link` 重写 XHTML 的 stylesheet `<link>`；`resource.delete` 不能删 OPF/NCX/Nav 或最后一份 XHTML；`toc.generate` 按标题正则生成 TOC；`metadata.update` 支持任意 DC 字段，`_remove` 删除字段。

整理伪段落时使用 `paragraphs.analyze` → `paragraphs.plan` → `paragraphs.apply` →
`transaction.preview` → `transaction.commit`。这条流程复用菜单功能的保守 DIV/CSS
引擎；不要用正则逐段改写，也不要在 `paragraphs.apply` 前调用
`transaction.begin`。`apply` 会核对计划 ID、摘要、书籍/XHTML/CSS 修订并自行创建
独占暂存事务；Edit 模式批准卡可只勾选计划内的一部分独立 XHTML 组，省略选择则保持全量
计划语义。成功也不代表已写入活书。完整协议、错误和证据见
[Native Agent 原生段落计划工具](AgentNativeParagraphTools.md)。

其中 `paragraphs.analyze.files` 默认分页 20 项、最多 50 项，完整 `summary` 不随页窗口缩减。
续页时必须重复相同资源范围与转换选项，并确认 `analysis_id` 一致；变化时从 offset 0 重读。
全部页读完后才能用最新 analysis ID 调用 `paragraphs.plan`。工具内部仍分析并保留完整选择范围，
分页不会令后续计划漏文件。

`paragraphs.plan` 的 `changes` / `operation_groups` 默认共用 10 项页窗口、最多 20 项；完整
summary、plan ID 和 digest 不随窗口缩减。必须用相同 analysis ID 与资源选择，从 offset 0 沿
`review_next_offset` 连续读到 `review_complete=true`。缺页或跳页会重置服务端累计审阅，未完成
时 `paragraphs.apply` 以 `PLAN_REVIEW_INCOMPLETE` 拒绝。Dock 也按相同计划/书籍绑定聚合全部
操作组，页未齐时不会启用 Edit 批准；差异卡和 Conversation 导出仍逐页呈现。

调整既有目录层级时使用 `toc.inspect_hierarchy` → `toc.plan_transform` →
`toc.apply_transform` → `transaction.preview` → `transaction.commit`。不要预先调用
`transaction.begin`，也不要为目录升降级改写 XHTML 标题。计划绑定当前会话、书籍
修订、完整目录树和 Nav/NCX 精确源码；apply 只创建暂存事务。纯层级写回保留原节点
属性、内联标记、标题、目标、先序及非 TOC 区域。详见
[Native Agent 原生目录层级工具](AgentNativeTocTools.md)。

`toc.inspect_hierarchy` 默认分页 100 项、最多 500 项，返回兼容的 `node_count` 以及标准
`total_count`、`returned_count`、`has_more` / `next_offset`。超出目录结尾的 offset 会归一为
总数并返回稳定空页；目录未变化时各页的 `snapshot_id` 相同。必须沿 `next_offset` 读完层级
后再规划，因为新的 inspect 会刷新当前 snapshot 并使此前的 TOC plan 失效。

`python.inspect` 使用 Live Python v2 做只读统计，可在 Ask 模式调用；它在 RPC 层拒绝
Book 写入，成功时不增加 Agent revision。`python.run` 保留兼容默认 `mode=edit`，需要只读
时也可显式传 `mode=read`。两者都把临时 `.py` snippet 交给
`live_launcher --snippet`，绑定 `plugin`（`plugin.book` / `plugin.editor`），而非旧 ZIP
插件。读取 XHTML 可用 `plugin.book.text_resources()`，再用 `read_many([Resource])`；
`read_text()` 返回记录而非纯字符串。用 `print()` 输出报告，成功时也会返回有界
stdout/stderr。Snippet 顶层可用 `plugin`，也可定义 `def run(plugin)` 或设 `result`；
后两者的值是**退出状态**，`0` / `None` 表示成功，不能把报告字符串放入 `result`。
脚本失败会返回具体说明和输出；脚本上限 64KiB，输出预览合计 8KiB，进程采集每个输出流最多保留
32,768 个 UTF-16 单元但仍记录完整长度。stderr 有独立预览预算，不会被大量 stdout 完全挤掉。编辑模式会立即
作用于活书，须先提交或回滚未完成的 Agent 事务。Memory 测试工作区返回
`LIVE_PYTHON_UNAVAILABLE`。优先使用 typed 工具。

格式不是固定的：标题/插图标记都通过工具参数里的 regex 传入。`ln-template-typeset` 只是一套可选默认启发式；通用流程见 skill `book-structure`。目前仍不能把字体/图片二进制塞进模型，也不能改 EPUB3 landmarks/page-list。

## 按模板灌文稿（可选捷径）

若当前书碰巧是「封面/彩页/Section」那类轻小说模板，仍可用 `manuscript.parse` + `content.typeset_from_manuscript`。更稳妥的通用做法是：`content.wrap_plain`（自带 heading_pattern）→ `content.split` → `image.insert` / `spine.set` / `toc.generate`。

默认章节识别覆盖 `第N話/章/卷`，以及带或不带全角空格的 `序章`、`幕間`、`間章`、`楔子`、
`終章`、`最終章`、`尾聲`、`後記`、`番外`、`題外話`、`プロローグ`、`エピローグ`、`あとがき`
（标题词后须为行尾、空白或冒号，且行不长于 40 字，避免把“後頭傳來…”当标题）。原稿有
`目錄` 时，目录里列出且在正文中独立成行重复出现的行（如 `1.玲琳，互相交換`、`特別篇　…`）
也按章节处理，目录本身不会被当成章节。插图标记接受 `［插图：name］`、`【插圖：name】`、
`[插圖 007]`、`（插圖001）` 等方/圆/尖括号写法，冒号可省略。解析器与模板引擎共用同一规则。

模型**禁止**让你去书籍视图里全选粘贴。

`resource.patch_fragment` 用 **当前原文子串** 定位，不要让模型数字符偏移。必填
`expected_text`（从 `read_fragment` 的 `text` 原样复制，可以是一整行），它和替换文本分别
最多 8,192 个 UTF-16 单元；更长修改应拆成多个小补丁。子串出现多次时用 `start_line`
（来自 `read_fragment.lines` 的 1-based 行号）消歧；如果调用同时给了另一个可匹配范围，
`start_line` 仍决定目标。区间不能切到半个标签（例如把 `</title>` 切成 `</titl`）。预览会带
staged excerpt。`read_fragment` 的 `resource_revision` 用于 `patch_fragment.expected_resource_revision`；
`book_revision` 用于 `transaction.commit.expected_book_revision`。旧参数 `expected_revision` 暂时兼容。
资源修订与书籍修订不能互相推算；资源冲突返回 `RESOURCE_REVISION_CONFLICT` 和当前资源修订。
事务内 `read_fragment` 会读取暂存文本，提交后须重新读取受影响资源的修订。
压缩历史后，若请求估算仍超过模型上下文预算，会在发送前报 `CONTEXT_BUDGET_EXCEEDED`。
一次运行中已有提交而随后失败或停止时，对话会显示“部分应用”摘要。提交已作用于当前书，但 Agent 未保存 EPUB；继续前须重读受影响资源并完成验证。

重复或不匹配错误只返回前 20 个候选位置、最多 512 单元的 expected/actual/context 预览，
并用原始长度和截断标志说明省略；不会把整章错误范围复制进 transcript。候选超过 20 项时
只有 `occurrence_count_lower_bound`，不应把它当成精确总数。重新读取更长的独特子串，或用
准确 `start_line` 消歧。

发给模型的 function 名会把点换成下划线（`book.summary` → `book_summary`），因为 DeepSeek/OpenAI 只接受 `^[a-zA-Z0-9_-]+$`。内部仍用带点的名字。

没有 shell，没有技能脚本，不会把字体二进制或整本书 XHTML 送给模型。若提交时的
`expected_book_revision` 与当前书籍 revision 不一致，会返回 `BOOK_REVISION_CONFLICT`，不会改书。
提交前还会比较事务开始时的精确 OPF 源码、每份已暂存正文的原文、重命名/删除资源基线，
以及需要改写的 Nav/NCX 原文；因此用户在 preview 后从 GUI 修改目标内容，即使内部书籍计数尚未
更新，也会拒绝旧计划并保留用户改动。`metadata.update`、`spine.set/sort` 和资源结构操作最终
走 OPF 的局部源码补丁，保留未涉及的注释、前缀、属性引号、换行和私有扩展。

HTTP 出错时 Error 卡会带上状态码和服务器返回的 `error.message`；配置的 API Key 若被
服务端回显，会在写入 transcript 和 HTTP trace 前替换为 `[redacted]`。

## 模型与 Thinking

在 **偏好设置 → Native Agent** 中选择提供商并配置密钥。模型在这里选定，Agent 停靠栏不再填写模型名。

| 提供商 | Chat Completions | 模型列表 |
|---|---|---|
| **DeepSeek** | `https://api.deepseek.com/chat/completions` | `GET https://api.deepseek.com/models` |
| **OpenCode Go** | `https://opencode.ai/zen/go/v1/chat/completions` | `GET https://opencode.ai/zen/go/v1/models` |
| **OpenRouter** | `https://openrouter.ai/api/v1/chat/completions` | `GET https://openrouter.ai/api/v1/models?supported_parameters=tools` |
| **Custom** | 你填写的 OpenAI 兼容 URL | 从同一 origin 推导 `/models` |

点 **Refresh models** 会向服务器拉取模型 id 以及它公布的参数（context length、`supported_parameters` 里的 tools / reasoning）。不要手抄模型名；列表来自服务器。密钥只存在本机 Sigil 设置里，不会进入 transcript、崩溃日志、导出文件或 EPUB。

OpenCode Go 的 `/models` 只返回模型 ID，没有公布每个模型的 API 协议。其文档把部分模型分配给 `/responses` 或 `/messages`；当前 Native Agent 只实现 Chat Completions。设置页会标明这些模型需要的端点，选择后发起请求会立即给出说明，不会把它们误发到 `/chat/completions`。OpenCode Go 请求使用 `Sigil-Enhanced-Native-Agent/1.0` 作为 User-Agent，并在同一 Agent 会话的每次模型请求中发送相同的 `x-opencode-session`；连接测试使用独立的会话 ID。

刷新在后台执行，设置页显示 **Loading models…**，完成后才以启动请求时冻结的 provider
写入内存缓存。刷新与连接测试不会并发；关闭设置窗口会取消仍在等待的目录请求。HTTP
错误可显示状态和服务端说明，但其中回显的当前 API Key 会替换为 `[redacted]`。

若要验证所选模型能否真正接受对话请求，使用同一页的 **Test Chat Completions**，不要把
模型列表刷新成功当作鉴权/模型可用证明。探测不会发送当前书籍或 Agent 工具定义。

**First model output timeout** 默认 180 秒，可在 Native Agent 设置中调整。计时从发起
模型请求开始，到收到第一段推理、正文或工具调用为止；HTTP 响应头和 SSE keepalive 不算输出。
首段输出之后，连续 120 秒没有新的模型输出会中止流。连接测试使用独立的 15 秒上限，
不会等待设置中的首字超时。

请求体按提供商区分：

- DeepSeek：`thinking: {type: enabled|disabled}` 和 `reasoning_effort`
- OpenRouter：`reasoning: {effort, exclude: false}`（且只在该模型宣称支持 reasoning 时发送）；若所选 effort 不在模型的 `reasoning.supported_efforts` 中，改用模型公布的 `default_effort`，或发送 `enabled: true` 而省略 effort；并带 `HTTP-Referer` / `X-OpenRouter-Title`
- OpenCode Go / 其他：不发送 DeepSeek 的 `thinking` 字段，避免 400

协议仍是 OpenAI 兼容 Chat Completions。流式响应里 `reasoning_content`（以及 OpenRouter 的 `reasoning` 和结构化 `reasoning_details`）、`content`、`tool_calls` 分开解析。OpenRouter 的 `reasoning_details` 会保留文本、签名及加密块，并在后续请求原样回放；其他提供商在请求带 `tools` 时回放助手的 `reasoning_content`（否则部分推理模型会返回 400）。

### 流式界面刷新

Agent 仍逐段接收并记录模型输出，但停靠栏最多约每 33 ms 合并刷新一次 Thinking 和
Answer，避免长回复为每个 token 重新排版整个标签。请求完成、失败、取消、工具调用、换轮
或其他非增量事件到达前会同步冲刷尚未显示的文本；完整 assistant 消息还会校准最终正文，
因此合并刷新不会截断尾段或改变会话事件顺序。New Session 与 transcript 重置会丢弃属于旧
会话、尚未显示的缓冲，防止延迟计时器把旧回复写进新会话。

### Markdown 答复与书内定位

“You” 与 Answer 卡片按 GitHub 风格 Markdown 排版（标题、粗斜体、列表、引用、围栏代码、
行内代码、分隔线、表格）；Thinking、工具、审批和结果卡片一律按纯文本显示。流式阶段 Answer
保持可选中的原文，收到完整 assistant 消息后只解析排版一次。

安全边界：

- 解析启用 `MarkdownNoHTML`：模型写的 `<b>`、`<img>`、`<script>` 按字面显示；渲染后再移除全部
  图片（显示“[image not loaded]”）和所有非 `sigil-agent://location/<32 位十六进制>` 的链接，
  `http(s):`、`file:`、`javascript:`、`mailto:`、裸 URL 只保留可读文字，永不打开。
- 超过 65,536 个 UTF-16 单元的消息不解析，按纯文本显示并提示原因。
- 卡片保留原始 Markdown；**Copy** 复制原文而非渲染结果。会话事件、导出和模型历史不受
  渲染或加链接影响。

定位链接由停靠栏按当前书生成，模型不拼写内部 URI：

- 只识别当前书中真实存在、边界完整的 `book_path`（文本资源：XHTML、CSS、Misc 文本、OPF、
  NCX），写在行内代码或正文里均可；后缀、半截路径、URL、已有链接和围栏代码内不识别。
- `L数字` 表示 **XHTML 源码行号**（1 基，与 Code View 行一致），不是段落序号。整条答复只明确
  提到一个文件时，其中的 `L数字` 绑定到该文件；多文件答复只在“同一表格行恰好一个路径”时
  绑定；超出该资源行数、多文件歧义或无文件的 `L数字` 保持普通文字。
- 位置表记录 `book_session_id`、`resource_id`、生成时路径、类型与行号，以及资源全文 SHA-256；
  链接只含宿主签发的不透明 ID。悬停显示将打开的文件与行号。
- 单击时重新核验：书籍会话一致、资源仍在（按 ID，因此改名后跟随新路径）、行号内容指纹未变，
  然后打开 Code View 并跳到该行。目标资源内容变化（包括在前方插行）时不跳旧行，提示“原位置
  可能已变”，可选 **Open file** 只打开文件；撤销回原文后恢复精确跳转；其他资源的修改不影响。
  资源被删除、换书或 ID 未知时只显示说明，不打开任何东西。换书会丢弃旧书的位置表，New Session
  清空全部。
- 生成与点击链接都是只读的：不改 EPUB、modified、Book revision 或 Agent revision，也不调用工具。

系统提示词要求校对表格为每条可执行建议给出已核实的 `book_path` 与 `L数字` 源码行号
（单文件表格可在范围行写一次路径，跨文件表格逐行写路径），确认不了时如实说明，并禁止模型
自写 `sigil-agent://` 链接。精确 UTF-16 范围选中、正文段落定位、工具签发的 `location_ref`
与 `resource.resolve_location` 尚未实现（见 `todo/NativeAgentConversationMarkdownNavigationRequirements.md` P1）。

Native Agent 不调用 MCP，也不把 MCP 当作内部 RPC。`paragraphs.*` 与原生
`toc.inspect_hierarchy` / `toc.plan_transform` / `toc.apply_transform` 当前是 Native
Agent 专用工具，不在公共 `sigil.*` MCP catalog 中。

`python.inspect` 和 `python.run` 的工具结果包含 `plugin_run_id`。
在 **Plugins → Plugin Logs** 的筛选框中输入该 ID，即可查看对应的运行记录、
stdout、stderr 和宿主终态。

## 插件开发、打包与部署

在 Edit 或 Auto 模式中，Agent 可以直接为当前 EPUB 创建插件工程。临时工程由书籍窗口持有，
放在展开 EPUB 的临时目录旁边。更换或关闭书籍后，由 Sigil 的临时目录清理机制回收源码。
构建后返回的 ZIP 保存在用户配置目录，关闭书籍后仍可在 **Plugins → Manage Plugins** 安装。

| 工具 | 用途 |
| --- | --- |
| `plugin.project.create` | 新建带清单和入口的工程，默认 Live v2。需要上游兼容时显式指定 `legacy-v1` |
| `plugin.project.list` / `plugin.project.import` | 续用当前书籍的工程，或复制已安装插件以便修改 |
| `plugin.fs.list` / `plugin.fs.read` / `plugin.fs.write` | 按工程 ID 查看和编辑相对路径；写入校验工程 revision |
| `plugin.fs.patch` / `plugin.fs.rename` / `plugin.fs.delete` | 在临时工程内唯一精确替换、移动到空闲路径或删除文件。每次成功修改递增 revision。读取支持从 1 开始的闭区间行号，按 JSON 字节预算分页，续页改用 next_offset_utf16 并保留 end_line |
| `plugin.api.search` / `plugin.api.read` | 查询随应用附带的 v1、v2、OpenRPC 和 Python 库资料 |
| `plugin.env.probe` | 通过当前配置的 Live Python 查询版本和模块可发现性 |
| `plugin.check` | 检查清单、Python 语法及 run 入口，列出疑似旧 API 调用位置。最多 256 个 Python 文件、合计 4 MiB，不导入工程代码。依赖可用性另用 `plugin.env.probe` 检查 |
| `plugin.test.run` | 构建并通过真实 Live launcher 运行同一个候选 ZIP，读取当前 EPUB 的内存内容 |
| `plugin.package.build` / `plugin.release.inspect` | 构建 ZIP 或核对 ZIP、源摘要和已有运行证据 |
| `plugin.install` / `plugin.update` | 按用户目标安装或升级。升级对照当前安装摘要 |
| `plugin.version.list` / `plugin.version.rollback` | 查找历史版本，恢复代码和插件偏好 |

`plugin.test.run` 支持 Live v2 的 edit 和 validation command 插件。默认 `readonly` 拒绝写入。
`mode:"sandbox_copy"` 把已有文本资源的事务提交到该进程会话独有的内存副本，支持提交后读回、
XML 良构校验及最多 8 条变更片段。副本合计限 16 Mi 个 UTF-16 单元。结构、包、二进制、编辑器
写入和输入输出插件不在此范围内。两种模式均跳过模态显示并取消文件选择，记录退出码、源码
摘要和 run ID，保留错误输出尾部与最后一个 Python 栈帧。该隔离只覆盖宿主 Book API，
Python 仍有本机进程权限。请只运行可信代码。正式交互界面、实际落盘和 Legacy v1 需另行验收。Agent 管理的安装会校验工程是否
仍与归档一致；关闭书籍清理工程后，可以通过常规插件管理器安装返回的独立 ZIP。

在 Ask 和 Plan 模式中可查询文档和历史。仅编写插件时，Agent 返回 ZIP、源码版本和验证
结果；在用户要求部署时执行安装或更新。运行中的插件返回 `PLUGIN_BUSY`。
[插件打包和版本历史](LivePythonPluginAPI.md#build-deploy-and-restore-plugins)

## 导出

停靠栏 **Export** 菜单：

- **Conversation**：当前会话的 Markdown（用户 / Thinking / Answer / 工具），供阅读或贴给别人。导出的是原始答复文字，保留可读的文件名与 `L数字`，不含停靠栏内部定位链接。
- **Debug log**：JSON，含会话事件（不含逐 token 的 `assistant_delta`，只保留完整 assistant/tool 事件；请求终态保留本地响应延迟，完成事件还保留服务端报告的 token 用量）、提供商（不含密钥）、以及跨轮保留的 HTTP 追踪（请求体最多 64KB，响应保留头尾，并记录同一组安全的响应延迟整数）。API Key 和 `sk-…` 会被替换成 `[redacted]`。

## Harness

Agent 循环在 `AgentRunner` 里，不在 UI 类中：

1. 组装上下文与历史
2. 流式请求模型
3. 按权限 allow / ask / deny 处理工具
4. ask 时先发批准卡片，批准后才执行
5. deny / 用户拒绝 / 取消时仍写入一条 tool-role 结果（`PERMISSION_DENIED` 或 `CANCELLED`），避免下一次请求因缺 tool 消息而 400
6. 为整轮生成 `run_id`，在终态记录覆盖安全收尾的总耗时、模型请求数、工具调用数和带请求覆盖率的 token 汇总
7. 用 `request_id` 配对模型请求开始/成功/失败/取消事件，记录真实流式调用耗时、首字节/首个有意义模型事件和可用的服务端 token 用量
8. 在模型与工具边界复核运行开始时冻结的 `book_session_id`
9. 对符合条件的纯文本 commit 在写入前创建任务快照、写入后封存冲突基线
10. 把事件追加到会话日志（transcript 的唯一来源）

书籍写入走现有 Book / 事务 / 撤销机制。

### 长任务压缩与重复错误

模型输入估算或上次用量达到窗口的 75% 时，若可折叠旧工具轮次且步骤预算允许，
Agent 用当前连接发起一次无工具摘要请求，计入步骤和用量。只传有限的用户要求、可见回复与工具结果，
不传推理字段。结构化摘要包含目标、决定、结果和待办，随宿主的提交统计一起冻结。
响应无效、失败或放不下时保留宿主统计。模型笔记不能替代写入前的重新读取。

若模型因输出长度限制中断，宿主不派发该条回复中的工具，回滚未提交事务并提示缩小请求。
无法解析为 JSON 对象的非空工具参数会返回 `INVALID_ARGUMENTS_JSON`，避免意外按默认范围执行。

同一轮连续两次以相同参数调用同一工具并得到相同错误码时，模型会收到纠偏提示。
第三次连续失败时结束本轮，清理剩余调用和未提交事务，保留已提交的变更与错误记录。

### 本地回归

在启用测试的 macOS Debug 构建中，可用以下命令复跑 Agent、翻译、插件、预览滚动和本地化检查。
窗口集成测试使用合成书籍和隔离配置。真实模型调用另见[翻译自主执行验收](TranslationLiveAgentAcceptance.md)。

```sh
cmake --build cmake-build-debug -j 6
ctest --test-dir cmake-build-debug -j 4 --output-on-failure \
  -R '^(agent_|translation_|plugin_|preview_scroll_integration|live_plugin_|python_live_sdk|.*_translation_coverage|legacy_plugin_api_surface|preview_devtools_dock_contract|legacy_plugin_binary_epub[23]_integration)'
```

- `agent_prefix_cache` 检查工具按需加载、追问切换、摘要失败回退、错误熔断和截断回复。
- `agent_book_tools` 检查批量读取和补丁冲突时的原子性。
- `agent_plugin_development_integration` 使用真实启动器，检查源码分页、修订冲突、静态预检、
  副本提交后读回、无效 XHTML 拒绝以及长错误输出的末尾栈帧。
- `legacy_plugin_binary_epub2_integration` 和 `legacy_plugin_binary_epub3_integration`
  覆盖原有插件运行路径。Agent 的候选插件副本测试仍限 Live v2。
