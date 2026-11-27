# TRAIT C 引擎规格（trait_c.c → trait.exe）

本文件是 `源码/trait_c.c` 的唯一实现契约，也是应用侧客户端必须遵守的协议。
**语言工程与应用工程分开**：应用只通过 `trait.exe` 的 JSON-RPC 使用本语言，
不 import 任何引擎、不注入宿主。

---

## 1. 可执行程序与交互方式（全部要有，且都要被测过）

```
trait.exe --help                 帮助
trait.exe --version              版本（TRAIT 3.0.0 / 引擎 c）
trait.exe test [tests.json]      跑内置用例（默认同目录 trait.tests.json）
trait.exe run <f.tra> [JSON]     求值模块；给 JSON 时再调用 handle(JSON)
trait.exe call <f.tra> <fn> [JSON...]  直接调用函数（JSON 参数，可多个）
trait.exe ast <f.tra>            打印语法树（JSON）
trait.exe tokens <f.tra>         打印记号流（每行一个 JSON）
trait.exe -e "<源码>"            求值一段源码并打印结果 JSON
echo "1 2 +·" | trait.exe -      从标准输入读源码求值（管道）
trait.exe repl                   交互式 REPL（一行一条语句，空行执行，Ctrl+D 退出）
trait.exe --server [--store <path>] [--root <dir>]   JSON-RPC 服务（逐行）
```

`--server` 协议（每行一个 JSON，请求带 `id`，响应回同一个 `id`）：

| 请求 | 响应 |
|---|---|
| `{"id":1,"cmd":"ping"}` | `{"id":1,"ok":true,"value":{"engine":"trait","version":"3.0.0","mode":"c"}}` |
| `{"id":2,"cmd":"eval","source":"1 2 +·","name":"<eval>"}` | `{"id":2,"ok":true,"value":3}` |
| `{"id":3,"cmd":"call","file":"juan/a","func":"chuli","arg":{...}}` | `{"id":3,"ok":true,"value":...}` |
| `{"id":4,"cmd":"names","file":"juan/a"}` | `{"id":4,"ok":true,"value":["f1","f2"]}` |
| `{"id":5,"cmd":"store"}` | `{"id":5,"ok":true,"value":{"集合":条数,...}}` |
| `{"id":6,"cmd":"quit"}` | 退出（不响应） |

失败：`{"id":n,"ok":false,"error":{"code":"F13","lieu":"1:5","trace":[],"message":"..."}}`
`file` 可以是相对 `--root` 的路径（不带扩展名也认，自动补 `.tra`）。

---

## 2. 值模型

| 类型 | C 表示 |
|---|---|
| Entier | `long long`（64 位，越界 → F12） |
| Rationnel | `long long num, den`（den>0，约分；运算溢出 → F12） |
| Texte | UTF-8 字节串 + 码点长度（下标/切片按**码点**，`mesure` 给**字节数**） |
| Tableau | 动态数组，可变（`ajoute` / `bribe-écris` / `trie` 就地改） |
| Dictionnaire | 键值表，**键按 UTF-8 字节序**输出与遍历 |
| VRAI / FAUX | bool |
| NÉANT | null |
| Fonction | 名字 + 参数表 + 语句块 + 定义域 |

判真：`FAUX`、`NÉANT`、`0`、`0/1`、`""`、空表、空字典 为假，其余为真。
相等：数字按值、文本按字节、表/字典深比较、布尔只与布尔相等。
数字转文本：有限小数写小数（`7 2 /` → `3.5`），否则 `p/q`（`1 3 /` → `1/3`）。
JSON：数字、文本、布尔、null、序列、字典（键按字节序），函数 → `"FONCTION"`。

---

## 3. 语法（动词后置）

* 语句以 `·` / `∙` / `;` 收尾；换行不是分隔符；注释 `#` 或 `※` 到行尾。
* 文本字面量三种写法等价：`"…"`、`«…»`、`「…」`；转义 `\n \t \r \" \\ \'`。
* 绑定：`值 名字 est·`；重绑定 `值 名字 devient·`（名字必须已存在，否则 F11）。
* 栈顶绑定：`名字 est·`（把栈顶值绑定到名字）。
* 表达式：严格从左到右，无优先级；运算符可中缀也可后置（`2 3 +` ≡ `2 + 3`）。
* 块：`条件 si· ⟦…⟧ fin·`、`序列 v pour-chaque· ⟦…⟧ fin·`、`条件 tantque· ⟦…⟧ fin·`。
* 函数：`f 名 prend (a, b)· ⟦…⟧ fin·`；调用 `a b 名 applique·`。
* 取下标 `xs@0`、取字段 `d»"k"`。
* 字面量：`42`、`1.5`（=3/2）、`"文本"`、`«文本»`、`VRAI/FAUX/NÉANT`、`[1,2]`、`{"a":1}`。

保留字 = 简单动词 + 块动词 + 内置动词 + 13 个宿主动词名 + `VRAI/FAUX/NÉANT/et/ou/non` 等。

---

## 4. 内置动词（全部后置，参数个数固定）

| 动词 | 参数 | 语义 |
|---|---|---|
| mesure | 1 | 文本→UTF-8 字节数；表/字典→元素数；整数→十进制位数；NÉANT→0 |
| en_texte | 1 | 转文本 |
| en_nombre | 1 | 文本→数字（失败 NÉANT） |
| normalise | 1 | 约分 |
| bas / haut | 1 | 小写 / 大写（ASCII + 拉丁字母 U+00C0–U+024F；其它文字原样返回） |
| découpe | 2 | (文本, 分隔符) → 表；空分隔符按码点切 |
| recoud | 2 | (表, 分隔符) → 文本 |
| contient | 2 | (文本,子串)/(表,元素)/(字典,键) → 布尔 |
| clefs / teneurs | 1 | 字典的键 / 值（字节序） |
| ajoute | 2 | (表, 元素) → 新长度（就地） |
| bribe | 3 | (x, 起点, 长度) 按码点切片 |
| bribe-écris | 3 | (表, 下标, 值) 就地写槽，越界 F15 |
| trie / trié | 1 | 就地排序 / 返回副本 |
| somme | 1 | 求和 |
| champ | 3 | (字典, 键, 值) → 新字典；值为 NÉANT 时删除键 |
| json | 1 | 紧凑 JSON 文本 |

---

## 5. 宿主动词（**C 原生实现，不注入宿主**）

| 动词 | 参数 | 语义 |
|---|---|---|
| carnet_lister | (集合) | 读出集合（序列） |
| carnet_compter | (集合) | 条数 |
| carnet_lire | (集合, id) | 按 id 取一条（无则 NÉANT） |
| carnet_ecrire | (集合, 记录) | 无 id 追加（分配 max+1），有 id 覆盖 |
| carnet_fusionner | (集合, id, 变更) | 合并字段 |
| carnet_retirer | (集合, id) | 删除一条 |
| carnet_vider | (集合) | 清空 |
| horloge_maintenant | () | `YYYY-MM-DDTHH:MM:SS`（本地时间） |
| voix_dire | (文本) | 写 stderr |
| voix_signaler | (任意) | 事件（内存记，可忽略） |
| atelier_lancer | (文件, 函数, 参数序列) | 加载另一个 .tra 并调用，参数是序列 |
| atelier_evaluer | (源码) | 临时求值（独立作用域） |
| atelier_noms | () | 列出 `--root` 下所有 .tra（相对路径、无扩展名、按字节序排序） |

`--root` 缺省 = 进程当前工作目录；`atelier_lancer` 与 RPC 的 `file` 都相对 `--root`，
不带 `.tra` 会自动补。

存储：`--store` 指定的 JSON 文件，形状 `{集合: [记录…]}`；每次写操作后落盘（原子替换）。

---

## 6. 错误码

| 码 | 含义 |
|---|---|
| F01 | 非法字符 / 未知运算符 |
| F02 | 字符串未闭合 |
| F03 | 语句未以 `·` 收尾 / fin 后缺 `·` |
| F04 | 块未闭合 |
| F05 | 操作数缺失 / 表达式不完整 |
| F06 | `fin` 无块 / 字典括号错 |
| F07 | 块缺 `fin` |
| F08 | 块无动词 / 动词未知 |
| F09 | `prend` 缺函数名或参数名非法 |
| F10 | 名字未定义 |
| F11 | 重绑定不存在的名字 |
| F12 | 整数越 64 位 / 整数幂溢出 |
| F13 | 除零 / 模零 / 零的负幂 |
| F14 | 类型不符 |
| F15 | 下标越界 |
| F16 | 字段/键不存在 |
| F17 | 参数个数不对 |
| F90 | 内部/环境错误（递归过深、循环过长、IO 失败、文件找不到、函数不存在） |

错误对象还带 `message`（中文/法文说明）与 `trace`：**最多 5 个**动词/函数名，
**按由外到内**排列，取调用栈**最内层**的 5 个。

`lieu` 的写法是 `行:列`，都从 **1** 开始；列号**按码点**计（一个汉字 = 1 列，
不按 UTF-8 字节计）。

---

## 7. 平台实现细节

| 项 | 做法 |
|---|---|
| Windows 命令行参数 | `GetCommandLineW` + `CommandLineToArgvW` 重建为 UTF-8（否则中文/`·` 被 ANSI 代码页破坏） |
| Windows 文件路径 | 全部走宽字符 API（`_wfopen` / `FindFirstFileW` / `_wremove` / `_wrename`），支持中文目录 |
| 控制台 | `SetConsoleOutputCP(65001)`，输入输出按 UTF-8 |
| 整数中间量 | 有 `__int128` 时用它；MSVC 无则用 `long double` 兜底（只用于中间比较，结果显式取整） |
| 内存 | 进程级解释器，值不逐次释放；单文件实现，规模可控 |

## 8. 应用侧约束（小学语文耕读）

* 应用侧只允许 `subprocess` 启动 `TRAIT语言/可执行程序/trait.exe --server --store <moku/gongdu.json> --root <应用根>`；
* 不允许 `import trait`、不允许 `sys.path` 指向语言目录、不允许注入 Python 函数；
* 页面/业务/通用/SQL 四层代码零改动（语义不变，只换引擎）。
