# THK 声明式预设（`.txt`）语法与编写指南

本文档说明 [`rng_thk.dll`](README.md) 外部纯文本预设文件（`thk_presets/*.txt`）的语法规范、匹配与计数规则，以及探测怪物 THK 节点并编写自定义预设的流程。

---

## 一、预设文件存放路径与热加载工作流

1. **存放目录与编码**：
   - 将预设放在游戏目录 `nativePC\plugins\mhw_rng\thk_presets\<预设名>.txt`（例如 `thk_presets\fatalis_p1_nasty.txt`）。
   - 必须使用 **UTF-8（无 BOM）** 编码，扩展名必须为 `.txt`。
2. **游戏内热加载与调试命令**：
   - `$rng thk preset list`：列出 `thk_presets\` 下全部 `.txt` 预设与内置预设。
   - `$rng thk preset load <预设名>`：加载预设并自动开启总接管（不需要带 `.txt` 后缀）。
   - `$rng thk preset reload`：修改 `.txt` 并保存后立即热重读当前预设，**无需重编 DLL 或重启游戏**。
   - `$rng thk preset tag <标签名> on|off`：按标签即时启用或禁用预设内某一组规则。
   - `$rng thk preset off`：停用当前预设，恢复原版随机。

---

## 二、文件结构总览（4 类语句）

一个 `.txt` 预设由**注释/空行**、**顶部元信息**、**命名上下文块（`ctx`）**、**规则行（`rule`）**四部分组成：

```ini
# 以 # 或 ; 开头为整行注释；[section] 标题行会被自动跳过
name = my_monster_preset
desc = 某怪物测试预设
desc_en = Monster Test Preset
disable_tag = optional_hard

# 可选：定义可复用的上一招多槽位上下文（同名多个 ctx 之间为 OR 关系）
ctx tail_ctx mon=101 d=0 f=0,4 node=77 seg0=13..38

rule mon=91 d=0 f=0 node=12 seg0=1 -> 55:172,55:185 end=loop label="示例循环两连" label_en="Example 2-Step Loop"
```

1. **注释与空白**：
   - 整行以 `#` 或 `;` 开头视作注释；`[meta]`、`[rules]` 等方括号分节行会被忽略，仅作视觉分隔。
   - 在 `ctx` / `rule` 行中，引号外出现的 `#` 及其后方文本也会被当作行尾注释忽略。
2. **顶部元信息（允许 `=` 两侧带空格）**：
   - `name = <字符串>`：预设名称（若省略则取文件名）。
   - `desc = <字符串>` / `desc_en = <字符串>`（别名 `description` / `description_en`）：中英文一句话描述。
   - `disable_tag = <t1,t2,...>`（别名 `disable_tags`）：加载本预设时**默认禁用**的规则标签列表（全小写、逗号分隔）。
3. **命名上下文定义（`ctx`，必须写在引用它的 `rule` 之前）**：
   - 格式：`ctx <名称> [mon=...] [d=...] [f=...] [node=...] [seg0=...] [caller=...] [move=F:N,...]`
   - `<名称>` 长度不超过 **63 个 UTF-8 字节**，同名可写多行以表示多组 `(d, f, node, seg0, caller, move)` 槽位的逻辑 **OR**；单行内部各键之间为逻辑 **AND**。
4. **规则行（语法限制：每个 `key=value` 字段的 `=` 两侧不能有空格）**：
   - 必须以 `rule ` 开头，由空格分隔多个参数块：
     `rule [过滤条件...] -> <目标或序列> [步进/计数/上一招上下文/标签...]`
   - 正确写法：`mon=101 d=0 node=75,76 label="P1 <900 孕吐"`
   - 错误写法：`mon = 101`（`=` 两侧有空格会报错）或 `label=P1 <900`（含空格的值未加英文双引号）。

---

## 三、`rule` 字段完整参考手册

### 1. 节点匹配条件（Filter，全部满足才考虑命中）

未写出的过滤字段默认视为 `*`（不限制）。

| 键名 | 写法示例 | 说明 |
| :--- | :--- | :--- |
| `mon` / `monster` | `mon=101`、`mon=*` | 怪物 `MonsterID`（读取 `Monster + 0x12280`，如黑龙 `101`、金狮子 `91`）；`*` 或 `any` 表示任意怪物 |
| `d` / `depth` | `d=0`、`d=1`、`d=*` | THK 调用栈深度：`0` 为主文件（如 `_00.thk`），`1` 为子动作调用文件（如 `_55.thk`） |
| `f` / `file` | `f=0`、`f=0,4`、`f=55`、`f=*` | 当前执行节点所属 THK 文件槽位号，支持逗号分隔最多 **8 个**（`0` 常为怒前主战斗，`4` 常为怒后 `Combat_Rage`） |
| `node` / `nodes` | `node=75`、`node=75,76`、`node=*` | 当前节点数组下标（即 `seg[END] + 0x24 - 10000`），逗号分隔最多 **8 个** |
| `seg0` | `seg0=*`、`seg0=13`、`seg0=25+`、`seg0=1..9` | 本次 `RANDOM` 块第一个候选段的下标（游戏常用不同起始段区分方位/条件扇区） |
| `caller` / `callers` | `caller=75,76`、`caller=129,130` | 仅对 `d=1` 有效：匹配完整 Frame 0 调用链 `callerChain[]`，兼容直跳与 1-hop 包装节点，最多 **8 个** |
| `reg<0..21>` / `var_<0..21>` | `reg0=1`、`reg0=4..5`、`reg0=7+`、`reg0=..15`、`reg0=!=0`、`reg0>=7` | 实时读取 `cThinkEm + 0x640` 起的 22 个 THK 局部寄存器（`RegisterVar0..21`），支持精确值、闭区间、开区间与不等过滤；单条规则最多 **4 个**约束，完全无状态且不占计数槽（若上下文无有效 `cThinkEm` 则按不匹配处理） |
| `prev` / `prev_move` | `prev=55:175`、`prev=55:175,55:179` | 匹配上次实际执行的**具体招式**（控招与原版掷骰均记，`ENDR`/`RANDOM`/`ELSER` 控制流不覆盖）；最多 **8 个** `file:node` |
| `prev_d` / `prev_f` / `prev_node` / `prev_seg0` / `prev_caller` | `prev_d=0 prev_node=75 prev_seg0=36` | 内联匹配上一具体招式发起时的决策上下文（`LastMoveContext`）；所有已填字段之间为 **AND** 关系，**可不写 `prev=` 单独使用** |
| `prev_ctx` | `prev_ctx=tail_ctx` | 引用前面用 `ctx <名称> ...` 定义的命名多槽上下文（槽间 **OR**、与同规则内联 `prev*` 字段为 **AND**），无状态不占计数槽 |

- **`seg0` 语法细节**：
  - `*` / `any`：任意 `seg0`。
  - `13`：精确匹配 `seg0 == 13`。
  - `25+`：下界匹配 `seg0 >= 25`。
  - `25..99`：闭区间 `25 <= seg0 <= 99`（也可写 `..99` 表示 `<= 99`）。

> [!NOTE]
> **关于 `f=`（`.thklst` 引擎级槽位约定与不同怪物写法）**
> MHW 的怪物 AI 槽位表（`.thklst`）采用统一的引擎约定，常见槽号如下：
> - **`f=0`**：非怒主战斗（`Combat_Main`）
> - **`f=4`**：怒后主战斗（`Combat_Rage` / `THK_04`）
> - **`f=1` / `f=5`**：非怒 / 怒后入战（`Combat_Enter`）
> - **`f=11`**：骑乘（`Mount`）
> - **`f=55`**：招式子表 / 公共动作库（`Global`，`d=1` 在怒前怒后共用 `f=55`）
>
> 为任意怪物编写规则时，`f=` 有三种典型写法：
> 1. **怒前怒后共用同一套节点（如黑龙、煌黑龙等将 `_00.thk` 同时挂在槽 `0` 与 `4`）**：写 `f=0,4`，一次覆盖整场且不误伤骑乘（`f=11`）等其它槽位。
> 2. **怒前怒后节点不同，或想刻意区分“怒前一套、怒后另一套”策略**：拆成两条分别写 `f=0 ...` 与 `f=4 ...` 即可天然隔离。
> 3. **不按槽位区分（包含疲劳/特殊状态槽）**：写 `f=*` 或直接省略 `f=`，完全交给 `node`、`seg0` 与目标动作匹配。
>
> 实际开发未知怪物时无需猜测槽号，进任务开启 `$rng thk probe on <怪ID>` 后，在怒前、怒后分别看一次 `$rng thk nodes` 打印出的 `f=` 值再填入即可。

---

### 2. 目标分支与多步序列（Action，必填其一）

使用 `-> <步骤序列>`（等价别名 `seq=<步骤序列>` 或 `target=<步骤序列>`），多个步骤之间用**英文逗号 `,`** 分隔（最多 **16 步**）。

每个步骤支持两种组合符号：
- **加权概率组合 `+`**：写成 `A+B`（等权 50/50）或 `A(w1)+B(w2)`（例如 `55:217(50)+55:277(50)`），最多 **8 项**。引擎会使用微内核 `mhw_rng` 分配给该规则 `CondID` 的独立确定性 RNG 流按权重抽选，并在选中 `A` 或 `B` 后再反算 `u32`；当前候选表中不存在或权重为 `0` 的选项会被自动剔除后再按剩余权重归一化。
- **备选回退 `|`** ：写成 `主目标|备选`（如 `55:184|55:188`），支持嵌套在 `+` 的每一项内部（例如 `55:184|55:188(70)+55:297(30)`）。

| 目标写法 | 示例 | 匹配行为 |
| :--- | :--- | :--- |
| `<file>:<nodeId>` | `55:297`、`55:184\|55:188` | 匹配 `targetThkFile == file && targetNodeId == nodeId` 的候选（自动穿透 1-hop 局部封装跳转） |
| `A(w1)+B(w2)` | `55:217(50)+55:277(50)` | 按权重 `w1:w2` 从可行分枝中纯 RNG 随机抽取其一后再锁定 |
| `ENDR` / `RANDOM` / `ELSER` | `ENDR`、`RANDOM` | 匹配控制标记为对应类型（`0x80` / `0x40` / `0xC0`）且权重 `> 0` 的候选 |
| `seg:<段号>` | `seg:10` | 直接选中指定节点内 `segIdx == 段号` 的候选 |
| `cand:<序号>` | `cand:0` | 直接选中候选数组 `mgr + 0x40` 中的第 `<序号>` 项（从 `0` 开始） |
| `vanilla` / `pass` / `skip` / `-` | `55:185,vanilla,55:297` | 序列表内的**显式原版透传步**：消耗本步但不篡改本次抽签，直接放行给原版随机 |

> [!IMPORTANT]
> 纯 RNG 控招无法选中**当前候选表中不存在**或**原版权重 `<= 0`** 的分枝。如果某步的主目标与备用回退在当前候选表中都找不到，该规则本次**不会生效**，引擎将继续向下尝试下一条规则。

---

### 3. 序列表步进与结束策略（Sequence Options）

当序列长度 `>= 1` 时，引擎按如下参数决定第几步执行、以及播完序列后怎么处理：

| 键名 | 可选值 | 默认值 | 说明 |
| :--- | :--- | :---: | :--- |
| `end` | `loop` / `hold` / `once`（别名 `vanilla`） | `loop` | `loop`：播完从第 0 步循环；`hold`：播完停留在最后一步；`once`：播完一遍后退回原版随机 |
| `scope` | `fired`（别名 `rule`） / `node` / `total` | `fired` | `fired`：本规则实际触发才前进 1 步；`node`：按当前 `(d,f,node,seg0)` 节点访问次数 `nodeVisitNum - 1` 取步；`total`：按该怪物总决策次数 `totalDecisions - 1` 取步 |

---

### 4. 计数门控条件（CountGate，可选）

用于在特定次数窗口或周期内才激活规则：

| 键名 | 写法示例 | 说明 |
| :--- | :--- | :--- |
| `when` | `when=always` / `rule` / `node` / `total` / `move:<F>:<N>` | 统计基准作用域。未显式写 `when=` 时默认为 `always`；一旦写了 `min`/`after`/`max`/`until`/`every` 任一项，自动升级为 `when=rule` |
| `min` / `after` | `after=2`、`min=2` | 当前计数 `>= N` 时才允许触发（`0` 表示不设下限） |
| `max` / `until` | `until=5`、`max=5` | 当前计数 `<= M` 时才允许触发（`0` 表示不设上限） |
| `every` | `every=3`、`every=3:1` | 周期过滤：`every=P` 等价于 `every=P:0`（`P` 为周期，`:` 后为相位 `Ph`） |

**5 种 `when` 作用域与计数起点对比**：
- `when=rule`（别名 `matched`）：当前怪物触发到**本规则过滤条件**（无论是否跨过门控）的累计次数，**从 `1` 开始**（第 1、2、3... 次）。
- `when=node`：当前 `(d, f, node, seg0)` 节点的访问次数，**从 `1` 开始**。
- `when=total`：该怪物自生成/追踪以来的总 THK 随机决策数，**从 `1` 开始**。
- `when=move:<F>:<N>`：目标招式 `<F>:<N>` 已真实出现过的累计次数（包含受控与未受控的自然抽签，引擎会自动无失真观测），**从 `0` 开始**（尚未出过为 `0`，出过 1 次后变为 `1`）。
  - 例：`when=move:55:172 min=2` 表示“在本只怪物已经出过至少 2 次 `55:172` 后，本规则才接管”。
- **`every=P:Ph` 周期公式**：
  - 对 `rule` / `node` / `total`：要求 `(cur - 1) % P == Ph % P`。例如 `every=3:0` 命中第 **1, 4, 7...** 次；`every=3:1` 命中第 **2, 5, 8...** 次。
  - 对 `move:F:N`：要求 `cur % P == Ph % P`（以该招式前置发生次数取模）。

---

### 5. 标签、条件号与展示（Tags & Meta）

| 键名 | 示例 | 说明 |
| :--- | :--- | :--- |
| `tag` / `tags` | `tag=guard`、`tag=guard,far_single` | 给规则打上标签（逗号分隔）。只要该规则带有**任意一个**当前被禁用的标签，引擎便跳过该规则 |
| `cond` | `cond=1011` | 报告给微内核 `mhw_rng` 的 `CondID` 编号（用于 `$rng top` / `dump` 分组统计）；省略时预设规则从 `2001` 递增 |
| `label` / `label_en` | `label="P1 <900 孕吐" label_en="P1 Close Cone"` | 日志与 `$rng fatalis history` / `thk diag` 中显示的中英文标签；含空格时**必须用英文双引号**包裹 |
| 元信息字节上限 | `<= 63` UTF-8 字节 | `tag`/`tags`、`label`、`label_en` 与 `ctx <名称>` 内部存储均为 `char[64]`，超出 **63 字节**会被截断 |

---

## 四、执行优先级与计数器生命周期

1. **自上而下的首匹配原则（First-Match-Wins）**：
   - 先扫描玩家用 `$rng thk rule add` / `$rng thk seq` 临时添加的自定义规则（按添加顺序）；
   - 再扫描当前加载的 `.txt` 预设文件（严格按文件**从上到下**的书写顺序）。
   - 第一条同时满足“过滤条件通过 + 门控通过 + 候选表中存在可用目标”的规则会立刻生效并返回求解值，停止继续向下匹配。
   - **例外（主动放行）**：当 `vanilla` 步被执行，或 `end=once` 序列已经播完时，本次决策会明确退回原版随机，不会继续匹配后面的预设规则。
2. **多怪物实例自动归零与世界事件重置**：
   - 引擎内部按 `(Monster*, MonsterID)` 追踪最多 8 个活跃实例。重新接任务、换区新刷出怪物或同一场景同时存在多只同种怪物时，每只实例拥有独立的计数、序列游标与上一招上下文（`LastMoveContext`）；`$rng thk reset` 会将全部计数、游标与上一招上下文一并清零。
   - 若同时加载了 `mhw_world.dll`，引擎会在**进入任务、离开任务及返回标题画面**时自动清零全部运行时状态，避免上一场任务的 `prev*` / `prev_ctx` 或计数门控串入下一场战斗。

---

## 五、编写新怪物预设的工作流

> [!TIP]
> **推荐优先使用离线声明式 TOML 工具链**（[`tools/thk_meta_tool.py`](tools/thk_meta_tool.py) + [`docs/TOML_LANGUAGE_MANUAL.md`](docs/TOML_LANGUAGE_MANUAL.md)）：可直接静态反编译 `.thk` 中的距离/角度/阶段条件、`cands` 权重与多段副作用，并用 `query` / `coverage` / `compile` 自动生成本文档格式的 `.txt` 预设与 `ctx` 上下文块。下面流程适用于**游戏内临场探测**或**不借助离线解包直接手写简单规则**：

为未知怪物（例如 `MonsterID = 91` 金狮子）定制出招时，也可直接通过游戏内探测实时录制节点后手写 `.txt`：

### 第 1 步：游戏内开启实时探针
在聊天框输入：
```text
$rng thk probe on 91
```
进入战斗让怪物活动半分钟后，输入查看高频节点与现场日志：
```text
$rng thk nodes 91
$rng thk probe log
```

### 第 2 步：解析 `probe log` 输出并编写 `rule`
假设 `$rng thk probe log` 输出其中一行：
```text
#1[原] em=91 #42 d=0 f=0 node=12(n#18) seg0=1 cal=-1 -> 55:297 | [55:172(30),55:185(30),55:297(40)]
```
这一行包含了编写 `rule` 所需的全部字段：

| 日志片段 | 含义 | 对应的 `rule` 写法 |
| :--- | :--- | :--- |
| `em=91` | 怪物 `MonsterID` | `mon=91` |
| `d=0 f=0 node=12` | 调用深度 `0`、文件 `0`、节点 `12` | `d=0 f=0 node=12` |
| `seg0=1` | 本次分支扇区的起始段编号 | `seg0=1`（若该节点其他距离也共用可按需改 `*`） |
| `cal=-1` | 调用者节点（仅 `d=1` 时有效，如 `cal=75`） | `d=1` 且只想限某前驱招式时写 `caller=75` |
| `[55:172(30),55:185(30),55:297(40)]` | 本节点当前全部可选招式及权重 | 从中选择目标动作 `55:172` / `55:185` / `55:297` |

据此可写出如下规则：
```ini
rule mon=91 d=0 f=0 node=12 seg0=1 -> 55:172,55:185,55:297 end=loop label="三招循环"
```

### 第 3 步：保存并热重载调试
将文件存为 `nativePC\plugins\mhw_rng\thk_presets\rajang_test.txt`，游戏内输入：
```text
$rng thk preset load rajang_test
```
之后每次改动 `.txt` 只需输入 `$rng thk preset reload`；再用 `$rng thk stats 91` 或 `$rng thk diag` 观察实际命中情况、未命中日志以及最近一招上下文摘要 `Last move: f:n (from d=... f=... node=... seg0=...)`（用于核对 `prev*` / `prev_ctx` 条件）。

### 第 4 步：常用规则模板与黑龙预设示例

#### 模板 1：按 `seg0` 区分方位扇区，并设置备选回退
```ini
rule mon=101 d=0 f=0,4 node=77 seg0=1 -> 55:184 label="正面优先地毯火"
rule mon=101 d=0 f=0,4 node=78 seg0=* -> 55:184|55:188 label="无184时退而选188"
```

#### 模板 2：固定开场连招序列，随后退回原版随机（`end=once` + `vanilla`）
```ini
# 第1次进node=12强出55:172 -> 第2次放原版一次 -> 第3次强出55:297 -> 第4次起恢复原版
rule mon=91 d=0 f=0 node=12 seg0=1 -> 55:172,vanilla,55:297 end=once label="开场固定脚本"
```

#### 模板 3：按次数区间/周期介入（`after` / `until` / `every`）
```ini
# 仅在第 2 次和第 3 次命中该节点时强制 55:297，第 1 次与第 4 次以后恢复原版
rule mon=91 d=0 f=0 node=12 seg0=1 -> 55:297 after=2 until=3 label="第2~3次窗口强锁"

# 每 3 次进入该节点，第 1 次强制 55:172，其余放原版
rule mon=91 d=0 f=0 node=12 seg0=1 -> 55:172 every=3:0 label="每3次触发1次"
```

#### 模板 4：基于招式历史次数的反应规则（`when=move:F:N`）
```ini
# 当怪物累计出过至少 2 次 55:172（含原版自然打出）后，node=12 改锁 55:297
rule mon=91 d=0 f=0 node=12 seg0=1 -> 55:297 when=move:55:172 min=2 label="出满2次后变招"
```

#### 模板 5：按概率组合拆分（`A(w1)+B(w2)`）与 `tag` 分组（黑龙预设示例）
参考 [presets/fatalis_p1_nasty.txt](presets/fatalis_p1_nasty.txt)：
```ini
disable_tag = far_multi,bipedal_lock

# 1. `d=1 caller=...` 精确抑制特定招式下的随机派生：仅当由 75/76 唤起 55[87] 时选 ENDR
rule mon=101 d=1 f=55 node=87 caller=75,76 seg0=* -> ENDR cond=1012 label="P1 2足孕吐不派生扇火"

# 2. 四足后方优先：含 55:176(尾砸) 的后方扇区排最前，不含的前半扇区跳过并匹配下方规则
rule mon=101 d=0 f=0,4 node=105,106,110,111 seg0=* -> 55:176 cond=1025 label="P1 4足后方 尾砸"
rule mon=101 d=0 f=0,4 node=110,111 seg0=* -> 55:217(50)+55:277(50) cond=1024 label="P1 4足正面50/50 蓄力火/后撤地毯"

# 3. 通过互斥标签让 `$rng thk preset tag far_multi on` / `$rng fatalis far multi` 切换方案
rule mon=101 d=0 f=0,4 node=79 seg0=* -> 55:179 cond=1017 tag=far_single label="P1 2足>4500 单发火球"
rule mon=101 d=0 f=0,4 node=79 seg0=* -> 55:220 cond=1017 tag=far_multi label="P1 2足>4500 三连火球"
```

#### 模板 6：上一招及其发起上下文联动（`ctx` + `prev` / `prev_ctx` 与内联 `prev_node` / `prev_seg0`）
```ini
# 1. 多槽位 ctx 定义在前（同名多行表示 OR：曾从 n77.s13..38 或 n83.s13 发起招式）
ctx bi_far_tail mon=101 d=0 f=0,4 node=77 seg0=13..38
ctx bi_far_tail mon=101 d=0 f=0,4 node=83 seg0=13

# 2. 同时限定上一招目标动作与发起上下文（prev 与 prev_ctx 必须同时满足）
rule mon=101 d=0 f=0,4 node=77,78 seg0=* -> 55:179(50)+55:220(50) prev=55:175 prev_ctx=bi_far_tail label="远程甩尾后必单/三火球"

# 3. 仅限定发起上下文（不限具体招式），或单点直接内联 prev_d/prev_node/prev_seg0
rule mon=101 d=0 f=0,4 node=78 seg0=* -> 55:220 prev_ctx=bi_far_tail label="承接指定上下文节点"
rule mon=101 d=0 f=0,4 node=75 seg0=1 -> 55:297 prev=55:175 prev_d=0 prev_node=75 prev_seg0=36 label="近身正背甩尾后变招"
```

---

## 六、静态上限与排查清单

1. **静态数组与容量上限**（受限于无堆分配实时回调设计）：
   - 单条规则与单个 `ctx` 槽位中，`f`/`file`、`node`、`caller`、`prev`（及对应 `prev_f`/`prev_node`/`prev_caller`）各自最多 **`8` 个**；每条规则最多 **`16` 个序列步骤**，每个步骤最多 **`8` 个加权选项**。
   - 单只活跃怪物最多同时记录 `64` 种不同 `(d,f,node,seg0)` 节点、`64` 种招式 `file:node`，以及最多 **`1024` 条有状态规则计数槽（`kMaxRuleCounters = 1024U`，懒分配）**；无状态单步规则（如常规 `do`/概率组合/无计数序列、纯 `prev`/`prev_ctx` 上下文过滤）消耗 **`0` 槽位**。全局最多保留 `8` 个并发怪物实例槽。
   - `tag`/`tags`、`label`、`label_en` 与 `ctx` 名称最大有效长度为 **`63` 个 UTF-8 字节**。
2. **常见错误与现象排查**：
   - **加载报 `expected key=value`、`unknown key` 或 `unknown prev_ctx '<name>'`**：检查 `rule` / `ctx` 行内部是否在 `=` 两侧多写了空格、`label=...` 含空格却遗漏英文双引号 `"` 或误用了中文全角引号；若报 `unknown prev_ctx`，确认对应的 `ctx <name> ...` 定义写在引用它的 `rule` **上方**（且名称拼写一致）。
   - **中文 `desc`/`label` 聊天框乱码**：文件需保存为 **UTF-8 无 BOM** 格式。
   - **规则写了却从不触发**：
     1. 输入 `$rng thk diag` 查看最近一次未命中的 `(mon, d, f, node, seg0, caller, tgt0)`，核对实际 `seg0` 与预设是否一致（很多怪物同一个 `node` 按距离/角度拆出了多个不同的起始段 `seg0`）。
     2. 确认目标招式在当前候选表中是否存在且**权重大于 `0`**（权重为 `0` 的分枝原版也不会抽中，需要靠备选 `A|B` 兜底）。
     3. 若使用了 `prev` / `prev_d` / `prev_node` / `prev_seg0` / `prev_ctx`，输入 `$rng thk stats` 检查打印的 `Last move: f:n (from d=... f=... node=... seg0=...)`，确认上一招实际目标及发起上下文与规则一致（控制流节点 `ENDR`/`RANDOM`/`ELSER` 不会刷新 `Last move`）。
     4. 若文件上方已有另一条 `node` 相同的规则先匹配生效，导致下方同节点规则不会执行；应将范围更窄、带次数门控/`prev` 门控或特定标签的规则写在**更靠前的位置**。
   - **`presets/fatalis_p1_nasty.txt` 找不到时会怎样**：`fatalis_p1_nasty` 在插件内留有一份同格式的内置兜底文本，自定义其它名称的预设则必须存在于 `nativePC\plugins\mhw_rng\thk_presets\` 下。
