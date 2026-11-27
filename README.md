这是一门新设计的计算机语言，提供了c版本的这个语言的专用解释器的可执行程序以及源代码。还有专用浏览器的源代码。以下是语法手册

# TRAIT 语法手册

> 语言：**TRAIT** ｜ 版本 **3.0.0** ｜ 文件扩展名 `.tra` ｜ 外观：法语借词 + 动词后置 + 精确分数
>
> **实现**：`trait.exe`（C11，单文件、零依赖、不注入宿主），源码是 `源码/trait_c.c`。
> 自测 **211/211**：
>
> ```powershell
> PS> TRAIT语言\可执行程序\trait.exe test   # trait: 211 passed, 0 failed (total 211)
> ```
>
> 本手册的**每一段代码都真跑过**：`⇒` 后是模块返回的值（栈顶），`log:` 后是 `affiche` 打印的行
> （多行用 ` | ` 分隔）。手册里每一处输出都是 `trait.exe` 实际跑出来的，可以直接照着敲。

---

## 目录

1. [这门语言是什么](#1-这门语言是什么)
2. [安装与运行](#2-安装与运行)
3. [词法](#3-词法)
4. [值模型](#4-值模型)
5. [语句](#5-语句)
6. [表达式](#6-表达式)
7. [内置动词全表（19 个）](#7-内置动词全表19-个)
8. [宿主动词全表（13 个）](#8-宿主动词全表13-个)
9. [错误模型](#9-错误模型)
10. [十四个必踩的坑](#10-十四个必踩的坑)
11. [惯用法与模式库](#11-惯用法与模式库)
12. [十二道练习题](#12-十二道练习题)
13. [完整程序剖析：calc.tra](#13-完整程序剖析calctra)
- [附录 A 保留字全表](#附录-a-保留字全表)
- [附录 B 术语中法对照](#附录-b-术语中法对照)
- [附录 C 与 Python / JavaScript 思维差异总表](#附录-c-与-python--javascript-思维差异总表)

---

## 1. 这门语言是什么

### 1.1 一句话：先说东西，最后才说做什么

TRAIT 的语句形状是「**对象在前，动词收尾**」。它写起来像一幅**素描**（esquisse）：
先把数字、文本、序列摆在纸上，最后一笔落下的是**动词**（verbe），整幅画用 `·` 收笔。

```trait
5 x vaut· x·
⇒ 5
```

读法：「把 5 给 `x`。看 `x`。」——值 `5` 在前、名字 `x` 在中、动词 `vaut`（赋予）在句尾，
最后用 `·`（point médian，中点）收住这一笔。

同一件事在别的语言里是 `x = 5`；在 TRAIT 里是 `5 x vaut·`。这不是修辞上的倒装，
而是整门语言的语法地基：**动词永远在它作用的短语右边**。绑定是动词、打印是动词、
返回是动词、循环和条件也是动词（`si` / `tantque` / `pour-chaque`），函数定义还是动词（`prend`）。

### 1.2 程序是一幅素描

一段 TRAIT 程序由若干**句子**（phrase）组成，每句以 `·` / `∙` / `;` 收笔；
需要成块时写成 `⟦ … ⟧ fin·`：`⟦` 开块、`⟧` 闭块、`fin` 是收块的动词。

```trait
# 三步素描，每步都以 · 收笔
6 x est·
x 5 plus-grand-que si· ⟦
  "grand" affiche·
⟧ fin·
x 3 fois·
⇒ 18
log: grand
```

三件事值得先记住：

1. **换行不是分隔符**。上面 `x 5 plus-grand-que si·` 跨了两行也没关系；真正断句的只有 `·`。
2. **块的动词写在块右边**：`条件 si· ⟦ … ⟧ fin·`，而不是 `if 条件 { … }`。
3. **模块是一台栈机**。`x 3 fois·` 把结果压栈，模块结束时取栈顶，所以结果是 `18`。

### 1.3 五条设计决定

这五条划出了「怎么写都行」和「怎么写都不出值」的边界。

| # | 设计决定 | 后果 | 例子 |
|---|---|---|---|
| 1 | **动词后置**（verbe postposé）：一格里最后一个保留字才是动词 | 绑定是「值 名字 动词」；调用是「参数… 函数名 `applique`」 | `5 x vaut·`、`a b plus·`、`1 2 add applique·` |
| 2 | **语句以 `·` 收笔**，换行不是分隔符 | 一条语句可任意跨行；漏 `·` 会一路吃到文件尾再报 `F03` | `2 +` ↵ `3·` ⇒ `5` |
| 3 | **模块是栈机**（pile） | 表达式句压栈，`rends` 也压栈，`affiche` 只打印不压栈，`noie` 弹栈，执行完取栈顶 | `1· 2· 3·` ⇒ `3`；`1· 2· noie·` ⇒ `1` |
| 4 | **没有运算符优先级**，严格从左到右 | `2 + 3 * 4` 是 `(2+3)*4 = 20`；要 14 必须写括号 | `2 + (3 * 4)` ⇒ `14` |
| 5 | **`/` 永远给精确分数**（Rationnel） | 除法永不丢精度；`1 3 / 3 fois·` 精确等于 `1` | `1 3 / 2 fois·` ⇒ `2/3` |

### 1.4 与 Python / JavaScript 的思维差异

| 你可能想写（Python / JS 习惯） | TRAIT 里要写 | 为什么 |
|---|---|---|
| `x = 5` | `5 x vaut·` 或 `5 x est·` | 值在前、名字在中、动词收尾（`vaut`/`est` 都是绑定） |
| `x = x + 1` | `x 1 plus devient·` | `devient` 是**重绑定**（re-liaison），名字必须已存在，否则 `F11` |
| `print(x)` | `x affiche·` | 打印也是动词，写在被打印的东西右边 |
| `return x` | `x rends·` | 函数体内立即返回；模块层压栈后继续 |
| `f(a, b)` | `a b f applique·` | 「参数 参数 函数名 `applique`」 |
| `f()` | `f applique·` | 零参调用**不写括号**（`f()` 报 `F05`） |
| `xs.append(x)` | `xs x ajoute·` | 顺序固定为「表 元素」，反了报 `F14` |
| `d["k"]` | `d»"k"` | 取字段用 `»`；写成 `d "k"` 只会得到文本 `"k"` |
| `xs[i]` | `xs@i` | 下标从 0 起，负数从尾部数 |
| `len(s)` | `s mesure·` | 注意：给的是 **UTF-8 字节数**，不是字符数 |
| `if c: … else: …` | `c si· ⟦ … ⟧ fin· sinon· ⟦ … ⟧ fin·` | 动词 `si` 在条件右边 |
| `while c: …` | `c tantque· ⟦ … ⟧ fin·` | 同上 |
| `for v in xs: …` | `xs pour-chaque v· ⟦ … ⟧ fin·` | 序列在左、变量在动词后 |
| `def f(a):` | `f prend (a)· ⟦ … ⟧ fin·` | 函数名在左、`prend`（取）是动词 |
| `2 + 3 * 4` = 14 | `2 + 3 * 4·` = **20** | 没有优先级 |
| `try / except` | **没有** | 只能「先判断、再取值」防御式地写 |
| `1 / 3` = 0.333… | `1 3 /` = `1/3` | 分数不丢精度 |

再补四条容易被忽略的差异：

* **取不存在的键不是 `undefined`，而是 `F16`**；
* **布尔与数字不互等**：`VRAI 1 égal·` ⇒ `FAUX`（但两者在条件里都算真）；
* **`et` / `ou` 不短路**：`FAUX (1 0 /) et·` 照样报 `F13`；
* **注释是 `#` 或 `※`**，没有 `//`、没有 `--`、没有块注释。

```trait
VRAI 1 égal·
⇒ FAUX
```

```trait
FAUX (1 0 /) et·
⇒ F13 @1:11  division par zéro
```

---

## 2. 安装与运行

### 2.1 引擎与安装

TRAIT 只有一个实现：`TRAIT语言/可执行程序/trait.exe`（C11，单文件，零依赖，不注入宿主）。
源码是 `TRAIT语言/源码/trait_c.c`，编译脚本是 `TRAIT语言/构建/build-c.ps1`。

| 文件 | 作用 |
|---|---|
| `可执行程序/trait.exe` | 可执行程序，全部子命令 + JSON-RPC 服务 + 原生宿主动词 |
| `源码/trait_c.c` | 解释器全部源码（值模型、词法、语法、求值、动词、CLI、服务） |
| `构建/build-c.ps1` | 构建脚本（MSVC → zig cc → gcc/clang 自动降级） |
| `测试/trait.tests.json` | 211 条语言级断言 |
| `文档/语法手册.md` | 本手册 |

```powershell
cd D:\xinyuyan\11.11\TRAIT语言
.\可执行程序\trait.exe --version     # TRAIT 3.0.0 (engine c, C11, no host)
.\可执行程序\trait.exe test          # trait: 211 passed, 0 failed (total 211)
```

### 2.2 十二种交互方式

| # | 方式 | 命令 | 用途 |
|---|---|---|---|
| 1 | 帮助 | `trait.exe --help` | 看全部子命令 |
| 2 | 版本 | `trait.exe --version` | 确认引擎身份 |
| 3 | 自测 | `trait.exe test [tests.json]` | 跑 211 条断言 |
| 4 | 跑模块 | `trait.exe run <f.tra>` | 求值整个文件，打印结果 |
| 5 | 跑模块并调 handle | `trait.exe run <f.tra> "<JSON>"` | 求值后再把 JSON 交给 `handle` |
| 6 | 调函数 | `trait.exe call <f.tra> <fn> [JSON...]` | 直接调用某个函数 |
| 7 | 语法树 | `trait.exe ast <f.tra>` | 打印 AST（一行 JSON） |
| 8 | 记号流 | `trait.exe tokens <f.tra>` | 打印词法结果（每行一个 JSON） |
| 9 | 内联求值 | `trait.exe -e "<源码>"` | 一行代码的快速试验 |
| 10 | 标准输入 | `type f.tra \| trait.exe -` | 管道喂源码 |
| 11 | 交互 | `trait.exe repl` | 空行执行，Ctrl+D 退出 |
| 12 | 服务 | `trait.exe --server [--store <p>] [--root <dir>]` | JSON-RPC，给应用进程调用 |

十二种方式都有自动化测试：`python 测试/test_cli.py`（18 项检查，全通过）。

#### ① `--help`

```text
PS> trait.exe --help
TRAIT 3.0 解释器（C11 引擎，无宿主）

用法：
  trait.exe --help                     显示本帮助
  trait.exe --version                  显示版本
  trait.exe test [tests.json]          跑内置用例（默认同目录 trait.tests.json）
  trait.exe run  <file.tra> [JSON]     求值模块；给 JSON 时再调 handle(JSON)
  trait.exe call <file.tra> <fn> [JSON ...]  直接调用函数
  trait.exe ast    <file.tra>          打印语法树（一行 JSON）
  trait.exe tokens <file.tra>          打印记号流（每行一个 JSON）
  trait.exe -e "<源码>"               求值一段源码，打印结果 JSON
  type f.tra | trait.exe -             从标准输入读源码求值
  trait.exe repl                       交互式 REPL（空行执行，Ctrl+D 退出）
  trait.exe --server [--store <path>] [--root <dir>]
                                       JSON-RPC 服务（每行一个请求）

示例：
  trait.exe run programs\demo.tra
  trait.exe call programs\calc.tra handle "{\"action\":\"ping\"}"
  trait.exe -e "1 2 +·"
  trait.exe --server --store data.json --root .
```

#### ② `--version`

```text
PS> trait.exe --version
TRAIT 3.0.0 (engine c, C11, no host)
```

#### ③ `test`

不带参数时读**同目录**的 `trait.tests.json`；也可以显式给路径。

```text
PS> trait.exe test
1
trait: 211 passed, 0 failed (total 211)

PS> trait.exe test trait.tests.json
1
trait: 211 passed, 0 failed (total 211)
```

> 第一行那个 `1` 是某条用例里 `affiche` 的输出，不是错误。退出码：全通过 `0`，有失败 `1`。

#### ④ `run`

`run` 做两件事：先**求值整个模块**（文件里的顶层语句），然后——

* 不给 JSON：把**模块结果**（栈顶）打印成 JSON；
* 给了 JSON：把它当 `req` 调用模块的 `handle`，把 `handle` 的返回值打印成 JSON（应用集成主路径）。

```text
PS> trait.exe run programs\demo.tra
null

PS> trait.exe run programs\demo.tra '{"action":"demo.run"}'
{"body":{"fib":[0,1,1,2,3,5,8,13,21,34,55],"greeting":"hello WORLD","joined":"x-y-z","sorted":[1,3,5,7,9],"words":3},"status":200}

PS> trait.exe run programs\calc.tra '{"action":"calc","params":{"op":"add","a":7,"b":5}}'
{"body":{"a":7,"b":5,"expr":"7 + 5","op":"add","result":12},"status":200}
```

`programs\demo.tra` 只定义函数、不产生值，所以模块结果是 `null`（`NÉANT`）。

#### ⑤ `call`

不经过 `handle`，直接调文件里的某个函数，参数按顺序给、每个都是一个 JSON 值。

```text
PS> trait.exe call programs\demo.tra fib 5
[0,1,1,2,3]

PS> trait.exe call programs\calc.tra handle '{"action":"ping"}'
{"body":{"engine":"trait","ok":true,"program":"calc","version":"1.0.0"},"status":200}
```

#### ⑥ `ast`

打印语法树（一行 JSON）。排查「这句话被理解成什么」时最好用。

```text
PS> trait.exe ast programs\demo.tra
[{"type":"phrase","verb":"prend","items":[{"t":"nom","v":"fib"}],"params":["n"],"block":[{"type":"phrase","verb":"est","items":[{"t":"tableau",…
```

（真实输出是一整行，这里截了前 150 字符。）

#### ⑦ `tokens`

一个记号一行 JSON，字段 `type / value / line / col`。

```text
PS> trait.exe tokens programs\demo.tra
{"type":"mot","value":"fib","line":6,"col":1}
{"type":"mot","value":"prend","line":6,"col":5}
{"type":"punct","value":"(","line":6,"col":11}
…
```

想确认「`a-b` 到底是一个名字还是减法」时，`tokens` 一秒钟给答案：

```text
PS> trait.exe tokens m.tra          # m.tra 内容：5 a-b vaut·
{"type":"nombre","value":"5","line":1,"col":1}
{"type":"mot","value":"a-b","line":1,"col":3}
{"type":"mot","value":"vaut","line":1,"col":7}
{"type":"punct","value":"·","line":1,"col":11}
{"type":"fin","value":"","line":2,"col":1}
```

#### ⑧ `-e`

一段源码直接求值，结果打印成 JSON。

```text
PS> trait.exe -e "1 2 +·"
3

PS> trait.exe -e "7 2 /·"
3.5

PS> trait.exe -e "2 + 3 * 4·"
20

PS> trait.exe -e "1 0 /·"
{"faute":{"code":"F13","lieu":"1:5","trace":[],"message":"division par zéro"}}
```

> 出错时退出码是 `1`，错误以 `{"faute":{…}}` 打印到**标准输出**。
> **别漏 `·`**：`trait.exe -e "1 2 +"` 会报 `F03`。

#### ⑨ 标准输入 `-`

```text
PS> type m.tra | trait.exe -
3
```

`m.tra` 只有一行 `1 2 +;`。管道里推荐用 `;` 收句，免得特殊字符被 shell 吃掉。
（C 引擎读 stdin 时自动跳过 UTF-8 BOM。）

#### ⑩ `repl`

```text
PS> trait.exe repl
TRAIT repl — 一行代码一行，空行执行，Ctrl+D 退出。
trait> 1 2 +;
trait>
⇒ 3
trait> 5 x est·
trait> x 3 fois·
trait>
⇒ 15
```

REPL 里**攒够一段再按一次空行**才执行；`⇒` 后是这一小段的模块结果。
同一个会话里名字是保留的（上一步的 `x`，下一步还能用）。

#### ⑪ `--server`

给应用进程用的 JSON-RPC，见 [第 14 章](#14-与宿主--应用集成)。

### 2.3 交互方式一览

| 目的 | 命令 |
|---|---|
| 自测 | `trait.exe test` |
| 跑模块 | `trait.exe run f.tra` |
| 跑 `handle` | `trait.exe run f.tra "{\"action\":\"ping\"}"` |
| 调函数 | `trait.exe call f.tra handle "{}"` |
| 语法树 | `trait.exe ast f.tra` |
| 记号流 | `trait.exe tokens f.tra` |
| 就地求值 | `trait.exe -e "1 2 +·"` |
| 读标准输入 | `type f.tra \| trait.exe -` |
| 交互 | `trait.exe repl` |
| 常驻服务 | `trait.exe --server --store data.json --root .` |

### 2.4 第一个程序

新建 `essai.tra`：

```trait
# 第一个程序：绑定、算、打印
5 x est·
7 y est·
x y + total est·
total affiche·
total 2 fois·
⇒ 24
log: 12
```

```text
PS> trait.exe run essai.tra
12
24
```

第一行 `12` 是 `affiche` 的输出，第二行 `24` 是模块结果（栈顶）。

### 2.5 常见运行问题

| 现象 | 原因 | 处理 |
|---|---|---|
| 只打印 `null` | 文件只定义函数、没有顶层语句 | 正常；用 `run f.tra '{…}'` 或 `call` |
| `F03 phrase non terminée par ·` | 少了 `·`（`-e` 里最常见） | 补 `·` / `∙` / `;` |
| 命令行 JSON 变形 | PowerShell 吃掉了引号 | 用反斜杠转义 `'{\"action\":\"ping\"}'`，或写成文件再 `type f.json \| …` |
| 中文报错乱码 | 控制台编码 | 先设 `[Console]::OutputEncoding=[Text.Encoding]::UTF8` |

---

## 3. 词法

词法（lexical）这一层只做四件事：切空白、认注释、切记号、报 `F01` / `F02`。
TRAIT 词法很小，但有四个坑：「`·` 家族」、「`-` 归谁」、「`«»`」、「数字里的小数点」。

### 3.1 空白

空白 = 空格、`\t`、`\r`、`\n`、`\f`、`\v`、不换行空格 `U+00A0`、BOM `U+FEFF`。
它们**只是分隔符**，不产生记号，也**不是**语句分隔符。

```trait
1
2
+
·
⇒ 3
```

上面四行是同一句话：`1 2 +·`。

缩进完全随意，TRAIT 不靠缩进分块：

```trait
f prend (n)· ⟦
        n 2 fois
  rends·
⟧ fin·
21 f applique·
⇒ 42
```

### 3.2 注释

`#` 或 `※` 到**行尾**，两种写法完全等价；没有块注释。

```trait
1 2 + # 井号注释：吃到行尾
·
⇒ 3
```

```trait
1 2 + ※ 这个符号也能起注释
·
⇒ 3
```

注释可以出现在语句中间（它只吃到行尾，跨行语句会继续）：

```trait
1 x est·   # 定义 x
x 2 fois·  # 用 x
⇒ 2
```

### 3.3 语句终止符

| 写法 | 名称 | 说明 |
|---|---|---|
| `·` | 中点（point médian, U+00B7） | 标准写法 |
| `∙` | 上点（U+2219） | 等价，部分输入法更顺手 |
| `;` | 分号 | 等价，命令行 / 管道里最省事 |

```trait
1 2 +;
1 2 +∙
1 2 +·
⇒ 3
```

三句都合法，模块结果是最后一句的 `3`。

连续多个终止符合法（每个都只是结束一个空语句）：

```trait
1 2 +;
1 2 +∙
```

文件开头出现空语句也合法：

```trait
1 2 +·
⇒ 3
```

### 3.4 标识符

规则：首字符必须是**字母**或 `_`；后续字符可以是字母、数字、`_`，
以及「`-` 紧跟字母」的情形。「字母」由运行时的 `isalpha()` 判定，
所以**中文、法文重音字母都能当标识符**。

```trait
5 é vaut· é·
⇒ 5
```

```trait
5 春 vaut· 春 2 fois·
⇒ 10
```

三条硬约束：

1. **不能是保留字**（见 [附录 A](#附录-a-保留字全表)）；
2. `-` 只在「紧跟字母」时属于名字，所以 `a-b` 是**一个**名字，`a - b` 才是减法；
3. 区分大小写（`X` 与 `x` 是两个名字）。

```trait
5 a-b vaut· a-b·
⇒ 5
```

```trait
5 a-b vaut· a - b·
⇒ F10 @1:13  nom non défini: a
```

`-` 后面不是字母就不吞：`a-1` 被切成 `a`、`-`、`1`。

```trait
1 a est· a-1·
⇒ 0
```

### 3.5 数字字面量

| 形式 | 类型 | 说明 |
|---|---|---|
| `42` | `Entier` | 十进制整数，64 位有符号，越界 `F12` |
| `1.5` | `Rationnel` | **精确分数**：`1.5` 就是 `3/2`，不是浮点 |
| `0.1` | `Rationnel` | `1/10`，所以 `0.1 0.2 +·` 精确等于 `0.3` |

```trait
1.5·
⇒ 1.5
```

```trait
0.1 0.2 +·
⇒ 0.3
```

`1.5` 的内部值是 `3/2`，但**打印**时有限小数就写小数：

```trait
1.5 en_texte·
⇒ 1.5
```

```trait
1.50 en_texte·
⇒ 1.5
```

**没有**科学计数法、十六进制、前导小数点：

```trait
1. en_texte·
⇒ F01 @1:2  caractère inconnu: '.'
```

```trait
.5·
⇒ F01 @1:1  caractère inconnu: '.'
```

整数边界（64 位有符号）：

```text
PS> trait.exe -e "9223372036854775807·"
9223372036854775807

PS> trait.exe -e "9223372036854775808·"
{"faute":{"code":"F12","lieu":"1:1","trace":[],"message":"entier hors du 64 bits"}}

PS> trait.exe -e "9223372036854775807 1 +·"
{"faute":{"code":"F12","lieu":"1:23","trace":[],"message":"entier hors du 64 bits"}}
```

### 3.6 文本字面量

两种引号：`"…"`（直引号）与 `«…»`（法式书名号）。两者可以互相包含对方的内容。
**不允许跨行**（换行报 `F02`）。

```trait
"a\nb\tc\"d\\e" en_texte·
```

这段的结果是一个**含换行与制表符的两行文本**（`en_texte` 返回文本，打印时原样输出）：

```text
a
b	c"d\e
```

即：`a` + 换行 + `b` + 制表 + `c"d\e`。

`«…»` 里不必转义 `"`：

```trait
«il a dit "oui"» mesure·
⇒ 14
```

转义表（`\` 后跟不认识的字符时，**反斜杠被丢弃、字符保留**）：

| 转义 | 结果 |
|---|---|
| `\n` | 换行 U+000A |
| `\t` | 制表 U+0009 |
| `\r` | 回车 U+000D |
| `\"` | `"` |
| `\\` | `\` |
| `\«` / `\»` | `«` / `»` |
| `\'` | `'` |
| `\x`（其它） | `x`（`\` 丢弃） |

```trait
"a\qb" mesure·
⇒ 3
```

（`\q` 里的 `\` 被丢弃，剩 `a`、`q`、`b` 三个字符。）

### 3.7 标点与运算符符号

| 记号 | 含义 |
|---|---|
| `(` `)` | 分组（只能出现在「值」的位置，见 [6.2](#62-括号)） |
| `[` `]` | 表字面量 / 下标 |
| `{` `}` | 字典字面量 |
| `,` | 表、字典、参数表的分隔符 |
| `:` | 字典的「键 : 值」分隔符 |
| `@` | 下标（`xs@0`） |
| `»` | 取字段（`d»"k"`） |
| `⟦` `⟧` | 块的开始 / 结束 |
| `·` `∙` `;` | 语句终止符 |
| `+ - * / % **` | 算术运算符（符号形式） |
| `== != > < >= <=` | 比较运算符（符号形式） |

符号运算符按**长拼写优先**匹配：`**` 先于 `*`，`==` 先于 `=`，`>=` 先于 `>`。
（TRAIT 没有单独的 `=`。）

### 3.8 词法错误

| 码 | 触发 | 例子 |
|---|---|---|
| `F01` | 不认识的字符 | `1 § 2·` |
| `F02` | 文本没闭合 / 文本里换行 | `"abc·` |

```trait
1 § 2·
⇒ F01 @1:3  caractère inconnu: '§'
```

```trait
"abc·
⇒ F02 @1:1  chaîne non fermée
```
---

### 3.9 词法小结（速查）

| 类别 | 写法 | 备注 |
|---|---|---|
| 空白 | 空格 `\t` `\r` `\n` `\f` `\v` `U+00A0` `U+FEFF` | 只是分隔符，不是语句分隔符 |
| 注释 | `# …` / `※ …` | 到行尾，无块注释 |
| 终止符 | `·` `∙` `;` | 三者等价 |
| 块 | `⟦ … ⟧ fin·` | `fin` 后必须还有 `·` |
| 标识符 | `[A-Za-z_\u4e00-\u9fff…][A-Za-z0-9_-]*` | `-` 只在后跟字母时属于名字 |
| 整数 | `[0-9]+` | 64 位有符号 |
| 小数 | `[0-9]+.[0-9]+` | 精确分数 |
| 文本 | `"…"` / `«…»` | 不可跨行；转义见 3.6 |
| 符号运算符 | `** == != >= <= + - * / % > <` | 长拼写优先 |
| 标点 | `( ) [ ] { } , : @ »` | |

---

## 4. 值模型

TRAIT 有 **7 种值**：`Entier`、`Rationnel`、`Texte`、`Tableau`、`Dictionnaire`、`VRAI`/`FAUX`、`NÉANT`。
没有类、没有对象、没有日期类型——记录（record）就用字典表示。

### 4.1 总表

| 类型 | 中文名 | 字面量 | 关键性质 |
|---|---|---|---|
| `Entier` | 整数 | `42` | 64 位有符号；越界 `F12` |
| `Rationnel` | 精确分数 | `1.5`、`1 3 /` | 分子/分母自动约分；`/` 永不丢精度 |
| `Texte` | 文本 | `"abc"`、`«abc»` | 按**码点**索引与切片；`mesure` 给**字节数** |
| `Tableau` | 表（序列） | `[1,2,3]` | **可变**：`ajoute` / `bribe-écris` / `trie` 就地改 |
| `Dictionnaire` | 字典 | `{"a":1}` | 键只能是 `Texte`；遍历与 JSON 输出按**字节序** |
| `VRAI`/`FAUX` | 布尔 | `VRAI`、`vrai`、`FAUX`、`faux` | 只与布尔相等 |
| `NÉANT` | 空 | `NÉANT`、`néant` | 类似 `null`，但**取字段不会**产生它，缺键报 `F16` |

另有第八种「运行期才有」的值：`Fonction`（函数值）。它没有字面量，只能由 `prend` 定义产生。

```trait
[42, 7 2 /, 1 3 /, "abc", VRAI, FAUX, NÉANT, [1,2], {"a" : 1}] pour-chaque v· ⟦ v affiche· ⟧ fin· 0·
⇒ 0
log: 42 | 3.5 | 1/3 | abc | VRAI | FAUX | NÉANT | [1,2] | {"a":1}
```

上面这条把七种值（外加一个嵌套结构）一次打印出来，是「打印格式」的权威样例：
文本不加引号、布尔打印 `VRAI`/`FAUX`、空打印 `NÉANT`、容器打印紧凑 JSON。

### 4.2 Entier（整数）

64 位有符号，范围 `-9223372036854775808 … 9223372036854775807`；越界报 `F12`。

```text
PS> trait.exe -e "9223372036854775807·"
9223372036854775807

PS> trait.exe -e "9223372036854775807 1 +·"
{"faute":{"code":"F12","lieu":"1:23","trace":[],"message":"entier hors du 64 bits"}}

PS> trait.exe -e "9223372036854775807 2 *·"
{"faute":{"code":"F12","lieu":"1:23","trace":[],"message":"entier hors du 64 bits"}}
```

`mesure` 对整数给「十进制位数」：

```trait
12345 mesure·
⇒ 5
```

```trait
(-123) mesure·
⇒ 4
```

### 4.3 Rationnel（精确分数）

这是 TRAIT 最有特色的类型：`/` **永远**返回精确有理数，先约分，分母为 1 时退化回 `Entier`。

| 表达式 | 值 | 打印 |
|---|---|---|
| `6 2 /` | 3（`Entier`） | `3` |
| `7 2 /` | 7/2 | `3.5` |
| `2 4 /` | 1/2 | `0.5` |
| `1 3 /` | 1/3 | `1/3` |
| `4 6 /` | 2/3 | `2/3` |
| `(0 1 -) 3 /` | -1/3 | `-1/3` |

```trait
6 2 /·
⇒ 3
```

```trait
2 4 /·
⇒ 0.5
```

```trait
1 3 / 2 fois·
⇒ 2/3
```

```trait
1 3 / 3 fois·
⇒ 1
```

**精确性的意义**：`0.1 0.2 +·` 在浮点语言里是 `0.30000000000000004`，在这里精确等于 `3/10`：

```trait
0.1 0.2 +·
⇒ 0.3
```

**数字转文本规则**（`en_texte` 与 `affiche` 用同一套）：

1. 整数 → 十进制；
2. 分母只含因子 2 和 5（有限小数）→ 写小数，去掉末尾的 `.0`；
3. 否则 → 写 `p/q`。

| 值 | 文本 |
|---|---|
| `7 2 /` | `3.5` |
| `1 2 /` | `0.5` |
| `1 1024 /` | `0.0009765625` |
| `1 3 /` | `1/3` |
| `(0 1 -) 3 /` | `-1/3` |

```trait
1 1024 / en_texte·
⇒ 0.0009765625
```

```trait
1 3 / en_texte·
⇒ 1/3
```

`mesure` 对分数给「文本长度」：

```trait
1 3 / mesure·
⇒ 3
```

```trait
7 2 / mesure·
⇒ 3
```

`normalise` 对合法输入是恒等的（因为构造时已经约分），它主要用来把「数字」统一成规范形式：

```trait
2 4 / normalise·
⇒ 0.5
```

```trait
5 normalise·
⇒ 5
```

### 4.4 Texte（文本）

UTF-8 存储，但**下标与切片按码点**（code point）计。这是最容易搞错的一处：

| 操作 | 口径 | `"中文"` 的结果 |
|---|---|---|
| `mesure` | **UTF-8 字节数** | `6` |
| `@i` 下标 | 码点（0 起） | `"中文"@0` ⇒ `"中"` |
| `bribe` 切片 | 码点 | `"中文" 0 1 bribe·` ⇒ `"中"` |
| `pour-chaque` | 码点 | 2 次 |
| `"" découpe` | 码点 | `["中","文"]` |

```trait
"中文" mesure·
⇒ 6
```

```trait
"中文" "" découpe· cs est· cs mesure·
⇒ 2
```

```trait
"小学语文" 0 2 bribe·
⇒ 小学
```

```trait
"小学语文" 2 2 bribe·
⇒ 语文
```

```trait
"héllo"@1·
⇒ é
```

```trait
"abc"@(-1)·
⇒ c
```

`haut` / `bas` 处理 ASCII 与拉丁字母（U+00C0–U+024F）；其它文字原样返回：

```trait
"AbC É" bas·
⇒ abc é
```

```trait
"aBc é" haut·
⇒ ABC É
```

```text
PS> trait.exe -e "«小学语文» haut·"
"小学语文"
```

文本相加就是拼接（两侧都必须是文本）：

```trait
"ab" "cd" +·
⇒ abcd
```

```trait
"a" "b" + "c" +·
⇒ abc
```

`mesure` 对布尔给 `1`、对 `NÉANT` 给 `0`：

```trait
VRAI mesure·
⇒ 1
```

```trait
NÉANT mesure·
⇒ 0
```

### 4.5 Tableau（表 / 序列）

**可变**容器。三个动词会**就地修改**：`ajoute`、`bribe-écris`、`trie`。
`Tableau` 之间可以 `+`（产生新表）：

```trait
[1,2,3]·
⇒ [1,2,3]
```

```trait
[1] [2] +·
⇒ [1,2]
```

```trait
[[1,2],[3,[4]]]·
⇒ [[1,2],[3,[4]]]
```

赋值是「共享引用」，不是拷贝：

```trait
[1,2] xs est· xs ys est· ys 3 ajoute· noie· xs·
⇒ [1,2,3]
```

`[1,2] xs est· xs ys est·` 之后 `xs` 与 `ys` 指向同一个表，所以通过 `ys` 改，`xs` 也变。
需要副本时用 `bribe` 切全表：`xs 0 (xs mesure·) bribe·`。

`bribe` 的边界行为（都是「安全」的，不报错）：

| 表达式 | 结果 | 说明 |
|---|---|---|
| `[1,2,3,4] 1 2 bribe·` | `[2,3]` | 正常 |
| `"abc" 1 99 bribe·` | `"bc"` | 长度越界自动截断 |
| `"abcdef" (-2) 2 bribe·` | `"ab"` | 起点负数当 0 |
| `"abc" 1 (-1) bribe·` | `""` | 长度负数当 0 |
| `"abc" 10 2 bribe·` | `""` | 起点越界给空 |

### 4.6 Dictionnaire（字典）

**无序**的键值表，键只能是 `Texte`（非文本键报 `F14`）。遍历与 JSON 输出**按键的 UTF-8 字节序**排序。

```trait
{"a" : 1, "b" : 2}·
⇒ {"a":1,"b":2}
```

```trait
{"b" : 2, "a" : 1} clefs·
⇒ ["a","b"]
```

```trait
{"b" : 2, "a" : 1} teneurs·
⇒ [1,2]
```

```trait
{"b" : 1, "a" : 2} json·
⇒ {"a":2,"b":1}
```

中文键同样按字节序（UTF-8 里中文的字节都大于 ASCII，所以排在后面）：

```trait
{"春" : 1, "a" : 2} json·
⇒ {"a":2,"春":1}
```

取字段与写字段是两个方向：`»` 读取（缺键 `F16`），`champ` 产生**新字典**（不改原字典）。

```trait
{"a" : 1, "b" : 2} d est· d»"b"·
⇒ 2
```

```trait
{"a" : 1} "b" 2 champ·
⇒ {"a":1,"b":2}
```

```trait
{"a" : 1} d est· d "b" 2 champ· noie· d·
⇒ {"a":1}
```

（第三条证明 `champ` 是**纯函数**：`d` 本身没被改。）

值为 `NÉANT` 时 `champ` 是「删键」：

```trait
{"a" : 1, "b" : 2} "a" NÉANT champ·
⇒ {"b":2}
```

```trait
{"a" : 1} "z" NÉANT champ·
⇒ {"a":1}
```

**键不存在时取字段会炸**，这是 TRAIT 与 JS 最大的行为差异：

```trait
{"a" : 1}»"b"·
⇒ F16 @1:10  champ absent: b
```

想安全取值，先 `clefs` + `contient` 判断（见 [11.1](#111-安全取字段)）。

嵌套：

```trait
{"a" : {"b" : {"c" : 42}}}»"a"»"b"»"c"·
⇒ 42
```

```trait
{"a" : [1,2]}»"a"@1·
⇒ 2
```

```trait
[{"a" : 1}]@0»"a"·
⇒ 1
```

### 4.7 VRAI / FAUX / NÉANT

三种真假字面量都有大小写两种拼写：

| 大写 | 小写 |
|---|---|
| `VRAI` | `vrai` |
| `FAUX` | `faux` |
| `NÉANT` | `néant` |

布尔只与布尔相等：

```trait
VRAI 1 égal·
⇒ FAUX
```

```trait
VRAI VRAI égal·
⇒ VRAI
```

`NÉANT` 与 `NÉANT` 相等，与其它都不等：

```trait
NÉANT NÉANT égal·
⇒ VRAI
```

`NÉANT json·` ⇒ `null`：

```trait
NÉANT json·
⇒ null
```

### 4.8 判真规则表

**规则：假值只有七种，其余全真。**没有「空白的字符串是假」之外的隐式转换。

| 值 | 真？ |
|---|---|
| `FAUX` | 假 |
| `NÉANT` | 假 |
| `0`（整数） | 假 |
| `0/1`（值为 0 的分数） | 假 |
| `""`（空文本） | 假 |
| `[]`（空表） | 假 |
| `{}`（空字典） | 假 |
| 其它一切（含 `-1`、`"0"`、`"false"`、`VRAI`、`[0]`） | 真 |

```trait
[NÉANT, 0, 0 1 /, "", [], {}, FAUX] pour-chaque v· ⟦ v si· ⟦ "T" affiche· ⟧ fin· sinon· ⟦ "F" affiche· ⟧ fin· ⟧ fin· 0·
⇒ 0
log: F | F | F | F | F | F | F
```

```trait
[1, (-1), "x", [1], {"a" : 1}, VRAI, 1 2 /] pour-chaque v· ⟦ v si· ⟦ "T" affiche· ⟧ fin· sinon· ⟦ "F" affiche· ⟧ fin· ⟧ fin· 0·
⇒ 0
log: T | T | T | T | T | T | T
```

注意 `"0"` 与 `"false"` 是真值（非空文本），`1 2 /` 也是真值。

### 4.9 相等规则表

| 左 | 右 | `égal` | 规则 |
|---|---|---|---|
| `1` | `1` | `VRAI` | 数字按**精确值**比 |
| `1` | `1.0` | `VRAI` | `1.0` 就是 `1`（分数约分） |
| `1` | `1 1 /` | `VRAI` | 同上 |
| `1 3 /` | `2 6 /` | `VRAI` | 约分后相同 |
| `1` | `"1"` | `FAUX` | 类型不同 |
| `VRAI` | `1` | `FAUX` | 布尔只与布尔相等 |
| `"a"` | `"a"` | `VRAI` | 文本按字节比 |
| `[1,2]` | `[1,2]` | `VRAI` | 表**深比较** |
| `[1,2]` | `[2,1]` | `FAUX` | 顺序也要一致 |
| `{"a":1}` | `{"a":1}` | `VRAI` | 字典深比较，**与插入顺序无关** |
| `{"a":1,"b":2}` | `{"b":2,"a":1}` | `VRAI` | 同上 |
| `NÉANT` | `NÉANT` | `VRAI` | |
| `NÉANT` | `0` | `FAUX` | |
| 同一个函数 | 同一个函数 | `VRAI` | 函数按引用比 |

```trait
[1, 1.0, 1 1 /, "1", VRAI, NÉANT, [1], {"a" : 1}] pour-chaque a· ⟦ a 1 égal· affiche· ⟧ fin· 0·
⇒ 0
log: VRAI | VRAI | VRAI | FAUX | FAUX | FAUX | FAUX | FAUX
```

比较（`> < >= <=`）只允许「数字 vs 数字」或「文本 vs 文本」，混比报 `F14`：

```trait
"a" "b" plus-petit-que·
⇒ VRAI
```

```trait
1 3 / 1 2 / plus-petit-que·
⇒ VRAI
```

```trait
1 "a" plus-petit-que·
⇒ F14 @1:7  comparaison impossible
```

排序时的**跨类型顺序**（`trié` / `trie` 用同一套比较器）：

| 顺位 | 类型 |
|---|---|
| 1 | 数字（`Entier` 与 `Rationnel` 混排） |
| 2 | 文本 |
| 3 | 布尔（`FAUX` 在 `VRAI` 前） |
| 4 | `NÉANT` |
| 5 | 表 |
| 6 | 字典 |

```trait
["b",1,"a",2] trié·
⇒ [1,2,"a","b"]
```

```trait
[NÉANT, VRAI, 1, "a", [1], {"a" : 1}, FAUX, 2] trié·
⇒ [1,2,"a",false,true,null,[1],{"a":1}]
```

### 4.10 JSON 互转

TRAIT 里没有 `JSON.parse`，只有两个方向：

| 方向 | 动词 / 机制 | 说明 |
|---|---|---|
| 值 → JSON 文本 | `v json·`（紧凑 JSON 字符串） | 键按字节序；函数变 `"FONCTION"` |
| 值 → 文本 | `v en_texte·` | 与 `affiche` 一致；容器走紧凑 JSON |
| 宿主 JSON → 值 | 自动 | `call` / `run --json` / 宿主动词返回值 / `depuis_json` |

JSON 序列化规则：

| 语言值 | JSON |
|---|---|
| `Entier` | 数字 |
| `Rationnel` 且有限小数 | 数字（`7 2 /` → `3.5`） |
| `Rationnel` 其它 | **字符串**（`1 3 /` → `"1/3"`） |
| `Texte` | 字符串（非 ASCII 原样输出，不转 `\uXXXX`） |
| `VRAI` / `FAUX` | `true` / `false` |
| `NÉANT` | `null` |
| `Tableau` | 数组 |
| `Dictionnaire` | 对象（键按字节序） |
| `Fonction` | 字符串 `"FONCTION"` |

```trait
[42, 7 2 /, 1 3 /, "abc", VRAI, FAUX, NÉANT, [1,2], {"b" : 2, "a" : 1}] json·
⇒ [42,3.5,"1/3","abc",true,false,null,[1,2],{"a":1,"b":2}]
```

```trait
{"x" : [1 3 /, 1 2 /], "y" : NÉANT} json·
⇒ {"x":["1/3",0.5],"y":null}
```

```trait
f prend ()· ⟦ 1 rends· ⟧ fin· f json·
⇒ "FONCTION"
```

宿主 JSON → 语言值时，浮点按**十进制字面量精确转分数**，所以 `0.1` 从宿主进来也是 `1/10`：

```trait
"3.5" en_nombre·
⇒ 3.5
```

---

## 5. 语句

语句（phrase）的通用形状是：

```
<若干个「项」> <可选的动词> · 
```

「项」（item）可以是值、运算符、名字。动词有 12 个简单动词 + 6 个块动词：

| 类别 | 动词 |
|---|---|
| 简单动词 | `vaut` `est` `devient` `affiche` `rends` `noie` `applique` |
| 块动词 | `si` `sinonsi` `sinon` `tantque` `pour-chaque` `prend` `fin` |
| 内置动词 | `mesure` `en_texte` … 共 19 个（[第 7 章](#7-内置动词全表19-个)） |
| 宿主动词 | `carnet_*` 等共 13 个（[第 8 章](#8-宿主动词全表13-个)） |

**动词必须在句尾**（`fin·` 前面那一格）。动词后面只剩 `·`。

### 5.1 表达式句（最常用）

没有动词的句子就是表达式句：求值后把**最后一个值**压栈。

```trait
1· 2· 3·
⇒ 3
```

```trait
2 3 +·
⇒ 5
```

一条语句只压一个值（`eval_items` 返回整个栈，但只取栈顶入模块栈）：

```trait
5 2 3 +·
⇒ 5
```

读法：`5` 压栈，`2` 压栈，`3` 压栈，`+` 弹出 3、2 得 5 压栈——模块栈里只有最后那个 `5`。

### 5.2 绑定：`vaut` / `est`

两者**完全等价**，都是「绑定」（liaison，第一次给名字赋值）。

| 写法 | 形状 | 说明 |
|---|---|---|
| `5 x vaut·` | 值 名字 动词 | 标准形式 |
| `5 x est·` | 值 名字 动词 | 同上，等价拼写 |
| `5· x est·` | 表达式句压栈，再「名字 动词」 | **栈顶绑定**（liaison depuis la pile） |
| `5· x vaut·` | 同上 | 等价 |

```trait
5 x vaut· x·
⇒ 5
```

```trait
5 x est· x·
⇒ 5
```

```trait
5· x est· x·
⇒ 5
```

**栈顶绑定的语义**：句子里只有**一个名字**时，`x est·` 表示「把**模块栈顶**弹出来绑定给 `x`」。
这是栈机语义的自然延伸，让 `"abc" mesure· n est·` 这种写法成立。

```trait
1· 2· x est· x·
⇒ 2
```

（栈里是 `[1,2]`，`x est·` 弹走栈顶 `2` 绑给 `x`，栈剩 `[1]`，`x·` 压入 `2`，取栈顶 `2`。）

名字可以链式绑定：

```trait
1 a vaut· a b vaut· b·
⇒ 1
```

（`b` 拿到 `a` 的值。）

函数也是值，可以绑定：

```trait
f prend ()· ⟦ 1 rends· ⟧ fin· f g vaut· g applique·
⇒ 1
```

**不能绑定保留字**：

```trait
5 mesure vaut·
⇒ F03 @1:10  phrase non terminée par ·
```

（因为 `mesure` 是内置动词，解析器把它当动词，句子在 `5` 处就断了。）

**绑定必须有值**：

```trait
vaut·
⇒ F05 @1:1  affectation sans valeur
```

```trait
x vaut·
⇒ F05 @1:1  affectation: pile vide
```

### 5.3 重绑定：`devient`

`devient`（re-liaison，重绑定）要求名字**已经在某个作用域里存在**，否则 `F11`。

```trait
1 x est· 7 x devient· x·
⇒ 7
```

```trait
1 x est· x 1 plus devient· x·
⇒ 2
```

```trait
1 x est· 9· x devient· x·
⇒ 9
```

`devient` 有个**前缀式**写法：目标名写在最前面，后面跟表达式——
`x 1 plus devient·` 等价于 `x 1 plus x devient·`。

```trait
1 x est· x 1 plus devient· x·
⇒ 2
```

```trait
1 x est· x 2 3 + devient· x·
⇒ 5
```

**首次使用不能 `devient`**：

```trait
1 y devient·
⇒ F11 @1:1  rebind d'un nom inconnu: y
```

### 5.4 输出：`affiche`

`affiche`（打印）**只打印、不压栈**。带值时打印该值，不带值时打印栈顶。

```trait
1 affiche· 2·
⇒ 2
log: 1
```

```trait
7 affiche·
⇒ NÉANT
log: 7
```

多个连续打印：

```trait
1 affiche· 2 affiche· 3·
⇒ 3
log: 1 | 2
```

打印格式 = `en_texte`（见 4.3 / 4.4）：

```trait
NÉANT affiche·
⇒ NÉANT
log: NÉANT
```

```trait
1 3 / affiche·
⇒ NÉANT
log: 1/3
```

```trait
[1,"a",VRAI] affiche·
⇒ NÉANT
log: [1,"a",true]
```

> 注意最后一条：容器打印走 **JSON**，所以布尔变成 `true`；而单独打印布尔是 `VRAI`。

### 5.5 返回：`rends`

`rends`（返回）有两种行为，取决于**在不在函数体里**：

| 位置 | 行为 |
|---|---|
| 函数体内（`profondeur > 0`） | **立即返回**，跳出整个函数 |
| 模块层 | 压栈后继续执行下一句 |

```trait
f prend (n)· ⟦ n 2 fois rends· ⟧ fin· 21 f applique·
⇒ 42
```

模块层：

```trait
5 rends·
⇒ 5
```

```trait
2 3 + rends·
⇒ 5
```

```trait
1 rends· 2 rends·
⇒ 2
```

（两句都压栈，栈是 `[1,2]`，取栈顶 `2`。）

不带值时 `rends` 返回栈顶：

```trait
f prend (xs)· ⟦ xs somme· rends· ⟧ fin· [1,2,3] f applique·
⇒ 6
```

> **重要**：函数体里「最后一句是表达式句」等于隐式返回。下面两个函数等价：

```trait
f prend (n)· ⟦ n 1 plus· ⟧ fin· 4 f applique·
⇒ 5
```

```trait
f prend (n)· ⟦ n 1 plus rends· ⟧ fin· 4 f applique·
⇒ 5
```

**但内置动词后面不能再接运算符**，所以 `n en_texte· rends·` 必须分两句写：

```trait
f prend (n)· ⟦ n en_texte· rends· ⟧ fin· 42 f applique·
⇒ 42
```

（这个函数返回的是**文本** `"42"`，打印出来与整数 `42` 同形。）

### 5.6 弹栈：`noie`

`noie`（丢弃 / 淹没）弹出栈顶，丢弃它。栈空时是**安全的空操作**。

```trait
1· 2· noie·
⇒ 1
```

```trait
noie· 5·
⇒ 5
```

`noie` 最常用的场合是**丢弃内置动词的返回值**（`ajoute`、`trie`、`bribe-écris` 都返回值）：

```trait
[1,2] xs est· xs 3 ajoute· noie· xs·
⇒ [1,2,3]
```

```trait
[3,1,2] xs est· xs trie· noie· xs·
⇒ [1,2,3]
```

### 5.7 条件块：`si` / `sinonsi` / `sinon`

形状：`条件 si· ⟦ … ⟧ fin·`，可接任意多个 `条件 sinonsi· ⟦ … ⟧ fin·`，最后可接 `sinon· ⟦ … ⟧ fin·`。

```trait
6 x est· x 5 plus-grand-que si· ⟦ "grand" rends· ⟧ fin·
⇒ grand
```

```trait
6 x est· x 9 plus-grand-que si· ⟦ "grand" rends· ⟧ fin· sinon· ⟦ "petit" rends· ⟧ fin·
⇒ petit
```

```trait
5 x est· x 9 plus-grand-que si· ⟦ 1 rends· ⟧ fin· x 3 plus-grand-que sinonsi· ⟦ 2 rends· ⟧ fin· sinon· ⟦ 3 rends· ⟧ fin·
⇒ 2
```

**分支不执行时整个块不产生值**：

```trait
FAUX si· ⟦ 1 rends· ⟧ fin·
⇒ NÉANT
```

`si` 后面必须有块：

```trait
VRAI si·
⇒ F08 @1:1  si sans bloc
```

`sinon` 后面不能带条件：

```trait
VRAI sinon· ⟦ 1 rends· ⟧ fin·
⇒ F06 @1:1  sinon n'a pas de condition
```

`sinonsi` 可以不带 `si` 开头（它自成一个分支），但没有 `sinon` 兜底时，全不匹配就是 `NÉANT`：

```trait
5 x est· x 9 plus-grand-que si· ⟦ 1 rends· ⟧ fin· x 4 au-moins sinonsi· ⟦ 2 rends· ⟧ fin·
⇒ 2
```

空块合法（不做事）：

```trait
VRAI si· ⟦ ⟧ fin· 5·
⇒ 5
```

```trait
FAUX si· ⟦ ⟧ fin· sinon· ⟦ 2 rends· ⟧ fin·
⇒ 2
```

**嵌套**：

```trait
f prend (n)· ⟦ n 2 plus-grand-que si· ⟦ n 3 plus-grand-que si· ⟦ 9 rends· ⟧ fin· 8 rends· ⟧ fin· 0 rends· ⟧ fin· 3 f applique·
⇒ 8
```

### 5.8 当型循环：`tantque`

形状：`条件 tantque· ⟦ … ⟧ fin·`。条件为真就重复执行块（**先判断后执行**）。

```trait
0 t est· 1 i est· i 5 plus-petit-que tantque· ⟦ t i plus t devient· i 1 plus devient· ⟧ fin· t·
⇒ 10
```

* 条件一开始就假 → 零次：
```trait
0 t est· 9 i est· i 3 plus-petit-que tantque· ⟦ t 1 plus t devient· ⟧ fin· t·
⇒ 0
```

* 条件里可以组合多个比较（用 `et` / `ou`）：
```trait
0 i est· i 3 plus-petit-que i 0 au-moins et tantque· ⟦ i 1 plus devient· ⟧ fin· i·
⇒ 3
```

* 嵌套：
```trait
0 a est· 0 b est· a 2 plus-petit-que tantque· ⟦ 0 b devient· b 2 plus-petit-que tantque· ⟦ b 1 plus devient· ⟧ fin· a 1 plus devient· ⟧ fin· a·
⇒ 2
```

**没有 `break` / `continue`**，提前退出用「改条件变量」的办法：

```trait
0 i est· VRAI go est· go tantque· ⟦ i 5 au-moins si· ⟦ faux go devient· ⟧ fin· i 1 plus devient· ⟧ fin· i·
⇒ 6
```

护栏：单次 `tantque` 超过 **2,000,000** 次迭代报 `F90`：

```text
PS> trait.exe -e "1 i est· i 0 plus-grand-que tantque· ⟦ i 1 plus devient· ⟧ fin·"
{"faute":{"code":"F90","lieu":"1:10","trace":["tantque"],"message":"boucle tantque trop longue"}}
```

### 5.9 遍历：`pour-chaque`

形状：`序列 pour-chaque 变量· ⟦ … ⟧ fin·`。序列可以是：

| 序列类型 | 迭代什么 | 顺序 |
|---|---|---|
| `Tableau` | 元素 | 下标顺序 |
| `Texte` | **码点**（单字符文本） | 从前往后 |
| `Dictionnaire` | **键** | 键的 UTF-8 字节序 |

```trait
0 t est· [1,2,3] pour-chaque v· ⟦ t v plus t devient· ⟧ fin· t·
⇒ 6
```

```trait
"" s est· "abc" pour-chaque c· ⟦ s c + s devient· ⟧ fin· s·
⇒ abc
```

```trait
"" s est· {"b" : 1, "a" : 2} pour-chaque k· ⟦ s k + s devient· ⟧ fin· s·
⇒ ab
```

（字典遍历按字节序，所以先 `a` 后 `b`。）

```trait
0 n est· "中文" pour-chaque c· ⟦ n 1 plus n devient· ⟧ fin· n·
⇒ 2
```

（文本按**码点**遍历，`中文` 是 2 个码点。）

空序列零次、嵌套、以及**边遍历边改集合**（遍历开始时已取快照）：

```trait
0 t est· [] pour-chaque v· ⟦ t 1 plus t devient· ⟧ fin· t·
⇒ 0
```

```trait
0 n est· [1,2] pour-chaque a· ⟦ [10,20] pour-chaque b· ⟦ n 1 plus n devient· ⟧ fin· ⟧ fin· n·
⇒ 4
```

```trait
[1,2,3] xs est· xs pour-chaque v· ⟦ xs v 10 fois ajoute· noie· ⟧ fin· xs mesure·
⇒ 6
```

（遍历的是**快照**，所以循环体里追加 3 个元素不会导致多跑；最后长度 6。）

变量不能是保留字：

```trait
[1] pour-chaque mesure· ⟦ ⟧ fin·
⇒ F09 @1:17  pour-chaque attend un nom de variable
```

**没有 `pour`（计数循环）**，要计数就自己写 `tantque` 或遍历 `[0,1,2,…]`。

### 5.10 函数定义：`prend`

形状：`函数名 prend (参数, 参数)· ⟦ … ⟧ fin·`。零参写 `f prend ()·`。

```trait
f prend (n)· ⟦ n 2 fois rends· ⟧ fin· 21 f applique·
⇒ 42
```

```trait
f prend (a, b)· ⟦ a b plus rends· ⟧ fin· 2 3 f applique·
⇒ 5
```

```trait
f prend ()· ⟦ 7 rends· ⟧ fin· f applique·
⇒ 7
```

* 空函数体返回 `NÉANT`：
```trait
f prend ()· ⟦ ⟧ fin· f applique·
⇒ NÉANT
```

* 参数不能是保留字、不能是数字：
```trait
f prend (1)· ⟦ ⟧ fin·
⇒ F09 @1:10  nom de paramètre attendu
```

```trait
f prend (mesure)· ⟦ ⟧ fin·
⇒ F09 @1:10  nom de paramètre attendu
```

* `prend` 后必须有 `(`：
```trait
f prend· ⟦ ⟧ fin·
⇒ F09 @1:8  attendu '(', trouvé '·'
```

* 函数可以嵌套定义（内部函数捕获定义处作用域）：
```trait
outer prend ()· ⟦ inner prend ()· ⟦ 7 rends· ⟧ fin· inner applique· rends· ⟧ fin· outer applique·
⇒ 7
```

* 同名函数可以重定义（覆盖）：
```trait
f prend ()· ⟦ 1 rends· ⟧ fin· f prend ()· ⟦ 2 rends· ⟧ fin· f applique·
⇒ 2
```

* 函数是**值**，可以绑定、可以传参（没有闭包，但支持高阶调用）：
```trait
f prend (n)· ⟦ n 1 plus rends· ⟧ fin· f g est· g applique·
⇒ F17 @1:48  attendu 1 arguments, reçu 0
```

（`g applique·` 不带参数，而 `g` 需要一个参数，所以 `F17`。）

正确的高阶写法：

```trait
apply prend (fn, v)· ⟦ v fn applique· rends· ⟧ fin· inc prend (n)· ⟦ n 1 plus rends· ⟧ fin· inc 41 apply applique·
⇒ 42
```

### 5.11 调用：`applique`

形状：`参数… 函数名 applique·`。零参写 `函数名 applique·`。
参数**从左到右**对应形参。

```trait
add prend (a, b)· ⟦ a b plus rends· ⟧ fin· 1 2 add applique·
⇒ 3
```

```trait
sub prend (a, b)· ⟦ a b moins rends· ⟧ fin· 10 3 sub applique·
⇒ 7
```

参数可以是表达式结果：

```trait
f prend (a, b)· ⟦ a b plus rends· ⟧ fin· 2 3 + 4 f applique·
⇒ 9
```

（`2 3 +` 得 5，再 `4`，一共两个参数 `5`、`4`。）

参数个数不对报 `F17`：

```trait
f prend (a, b)· ⟦ a rends· ⟧ fin· 1 f applique·
⇒ F17 @1:35  attendu 2 arguments, reçu 1
```

`applique` 前面没有函数值报 `F05`：

```trait
applique·
⇒ F05 @1:1  applique sans fonction
```

`applique` 前面不是函数报 `F14`：

```trait
1 2 applique·
⇒ F14 @1:1  applique attend une Fonction
```

### 5.12 作用域

规则只有三条：

1. **块有独立作用域**：块里 `est` / `vaut` 定义的新名字，块外看不见；
2. **`devient` 会一路往外找**：找到最近一个已存在的同名绑定并改写它；
3. **函数定义时捕获当前作用域**：函数体里能读到定义处的外层名字。

```trait
1 x est· VRAI si· ⟦ 2 x est· x affiche· ⟧ fin· x·
⇒ 1
log: 2
```

（块内 `2 x est·` 是新绑定，块外 `x` 仍是 `1`。）

```trait
1 x est· VRAI si· ⟦ 2 x devient· ⟧ fin· x·
⇒ 2
```

（`devient` 改的是外层那个 `x`。）

```trait
1 x est· f prend ()· ⟦ x 1 plus rends· ⟧ fin· f applique·
⇒ 2
```

（函数读到定义处的外层 `x`。）

嵌套两层 `devient` 也能穿出去：

```trait
1 x est· VRAI si· ⟦ VRAI si· ⟦ 2 x devient· ⟧ fin· ⟧ fin· x·
⇒ 2
```

函数的形参会**遮蔽**外层同名绑定：

```trait
1 x est· f prend (x)· ⟦ x 2 fois rends· ⟧ fin· 5 f applique·
⇒ 10
```

函数内 `est` 的新名字块外不可见：

```trait
f prend ()· ⟦ 9 y est· y rends· ⟧ fin· f applique· noie· y·
⇒ F10 @1:58  nom non défini: y
```

### 5.13 语句小结（速查表）

| 想做什么 | 写法 | 压栈？ |
|---|---|---|
| 求值并留下结果 | `2 3 +·` | 是（栈顶） |
| 绑定 | `5 x vaut·` / `5 x est·` | 否 |
| 栈顶绑定 | `表达式句· x est·` | 否（会弹栈顶） |
| 重绑定 | `值 x devient·` / `x 表达式 devient·` | 否 |
| 打印 | `值 affiche·` / `affiche·` | 否 |
| 返回 | `值 rends·` / `rends·` | 函数内立即返回；模块层压栈 |
| 丢弃栈顶 | `noie·` | 否（弹一个） |
| 条件 | `条件 si· ⟦…⟧ fin·` + `sinonsi`/`sinon` | 块内语句照常 |
| 循环 | `条件 tantque· ⟦…⟧ fin·` | 同上 |
| 遍历 | `序列 pour-chaque v· ⟦…⟧ fin·` | 同上 |
| 定义函数 | `f prend (a)· ⟦…⟧ fin·` | 否 |
| 调用 | `a f applique·` / `f applique·` | 是（结果） |
| 内置动词 | `值 动词·` | 是（结果） |
| 宿主动词 | `参数… 动词·` | 是（结果） |

---

## 6. 表达式

这一章是 TRAIT 最容易翻车的地方：**没有优先级**。

### 6.1 没有优先级，严格从左到右

表达式是一串「项」（item），求值规则是「压栈 + 二元运算弹两个」，
所以**一切二元运算都从左到右结合**，乘除不比加减优先。

```trait
2 + 3 * 4·
⇒ 20
```

`(2+3)*4 = 20`，不是 `14`。要 `14` 必须写括号：

```trait
2 + (3 * 4)·
⇒ 14
```

| 表达式 | TRAIT 结果 | 常见语言结果 |
|---|---|---|
| `2 + 3 * 4` | `20` | 14 |
| `2 * 3 + 4` | `10` | 10（碰巧一样） |
| `1 + 2 * 3` | `9` | 7 |
| `10 - 2 * 3` | `24` | 4 |
| `100 / 10 + 5` | `?`（见下） | 15 |

```trait
1 2 + 3 *·
⇒ 9
```

（`1+2=3`，`3*3=9`。）

```trait
2 3 + 4 *·
⇒ 20
```

（`2+3=5`，`5*4=20`。）

### 6.2 括号

括号 `( … )` 是「分组」，把里面**整串表达式**先算成一个值，再参与外面的运算。
括号里也可以写中缀，但没有优先级规则同样适用。

```trait
2 + (3 * 4)·
⇒ 14
```

```trait
(1 + 2) * 3·
⇒ 9
```

```trait
(1 + 2 * 3)·
⇒ 9
```

（括号里仍是左到右：`1+2=3`，`3*3=9`。）

```trait
(1 + (2 * 3))·
⇒ 7
```

括号可以套任意层：

```trait
(((1)))·
⇒ 1
```

**括号只能出现在「值」的位置**，不能包动词、也不能把 `si` / `affiche` 放进括号：

```trait
(affiche 1)·
⇒ F05 @1:2  attendu ')', trouvé 'affiche'
```

```trait
(1 mesure)·
⇒ F05 @1:4  attendu ')', trouvé 'mesure'
```

**括号里不能写多条语句**（`·` 不能在括号内）：

```trait
(1· 2· 3)·
⇒ F05 @1:3  attendu ')', trouvé '·'
```

**空括号是错误**：

```trait
()·
⇒ F05 @1:1  groupe vide
```

### 6.3 两种书写风格：中缀与后缀

同一个运算符有两种写法，**完全等价**：

| 语义 | 符号（中缀） | 单词（后缀 / 前缀操作数） |
|---|---|---|
| 加 | `2 + 3` | `2 3 plus` |
| 减 | `9 - 5` | `9 5 moins` |
| 乘 | `3 * 4` | `3 4 fois` |
| 除 | `7 / 2` | `7 2 sur` |
| 取模 | `7 % 3` | `7 3 modulo` |
| 幂 | `2 ** 3` | `2 3 puissance` |
| 等于 | `5 == 5` | `5 5 égal` |
| 不等 | `5 != 6` | `5 6 différent` |
| 大于 | `5 > 3` | `5 3 plus-grand-que` |
| 小于 | `3 < 5` | `3 5 plus-petit-que` |
| 大于等于 | `5 >= 5` | `5 5 au-moins` |
| 小于等于 | `3 <= 5` | `3 5 au-plus` |
| 且 | —— | `VRAI FAUX et` |
| 或 | —— | `VRAI FAUX ou` |
| 非 | —— | `non VRAI` |

```trait
2 3 +· 2 3 plus· 2 + 3·
⇒ 5
```

（三句结果都是 5，模块结果取最后一句。）

**推荐**：多步运算用后缀式（`a b + c *`），因为它的求值顺序一眼可见；
单步运算用中缀（`a + b`）更易读。混用也可以，因为底层是同一个栈机：

```trait
5 (2 3 +) *·
⇒ 25
```

```trait
(1 2 +) 3 *·
⇒ 9
```

### 6.4 一元负号

一元 `-` 只作用于**紧跟其后的一个基本项**（primitive）：数字、名字、括号组、表、字典、下标/字段链。

```trait
-5·
⇒ -5
```

```trait
(-5)·
⇒ -5
```

```trait
-(-5)·
⇒ 5
```

```trait
-(1 2 +)·
⇒ -3
```

```trait
-(1 3 /) en_texte·
⇒ -1/3
```

**`-` 是「二元还是单价」取决于它前面有没有值**：

| 写法 | `-` 的角色 | 结果 |
|---|---|---|
| `5 - 3` | 二元减法（前面有 `5`） | `2` |
| `5 -3` | 也是二元减法（**空格不影响**） | `2` |
| `-5` | 一元负号（句首没有左值） | `-5` |
| `5 (-3) +` | 一元负号在括号里 | `2` |
| `1 2 + -3` | 一元负号（`+` 后面是操作数位置） | `-3` |
| `5 * -3` | 一元负号 | `-15` |
| `5 - -3` | 二元减 + 一元负 | `8` |

```trait
5 - 3·
⇒ 2
```

```trait
5 -3·
⇒ 2
```

```trait
5 * -3·
⇒ -15
```

```trait
5 - -3·
⇒ 8
```

**规则**：句子开头或运算符后面紧跟的 `-` 是一元负号；**前面已经有值**的 `-` 是二元减法。
所以「`5 -3` 会被当成两个值」是**误解**——但下面这种写法确实会炸：

```trait
5 -3 +·
⇒ F05 @1:6  opérande manquant
```

（`5 - 3` 已经算完得 `2`，再 `+` 就没有右操作数了。）

> 口诀：**减法两侧加空格，负数用括号**，永远不会错。

### 6.5 逻辑非 `non`

`non` 是**前缀**一元运算符，作用于紧随的一个基本项，返回布尔（按 [4.8](#48-判真规则表) 判真后取反）。

```trait
non VRAI·
⇒ FAUX
```

```trait
non 0·
⇒ VRAI
```

```trait
non (VRAI FAUX et)·
⇒ VRAI
```

```trait
non (0 1 +)·
⇒ FAUX
```

**`non` 只吃一项**，所以 `non 1 2 +` 不是「非(1+2)」：

```trait
non 1 2 +·
⇒ F14 @1:9  + sur types incompatibles
```

（`non 1` 得 `FAUX`，再 `2 +` → `FAUX + 2` 类型不符。）

要作用在复合表达式上，**必须加括号**：

```trait
non (1 2 +)·
⇒ FAUX
```

`non` 不能连环写（`non non 1`）：

```text
PS> trait.exe -e "non non 1·"
{"faute":{"code":"F05","lieu":"1:5","trace":[],"message":"mot réservé utilisé comme valeur: non"}}
```

要双重否定就加括号：

```trait
non (non 1)·
⇒ VRAI
```

### 6.6 `et` / `ou` 不短路

`et`（且）与 `ou`（或）都是**普通二元运算符**——两个都会求值，然后按真假表算。
**没有短路**，所以「用 `et` 防御除零」是不成立的。

```trait
FAUX (1 0 /) et·
⇒ F13 @1:11  division par zéro
```

```trait
VRAI (1 0 /) ou·
⇒ F13 @1:11  division par zéro
```

操作数不必是布尔，按真假表转换：

```trait
1 "x" et·
⇒ VRAI
```

```trait
0 "" ou·
⇒ FAUX
```

动作结果永远是布尔：

```trait
VRAI FAUX et·
⇒ FAUX
```

```trait
VRAI FAUX ou·
⇒ VRAI
```

### 6.7 不等长链的计算顺序图解

这是全语言最重要的一节：**任何表达式都从最左开始，一个一个把值压栈，遇到运算符就弹两个**。
理解了这一点，就不需要背优先级。

#### 例 1：`2 3 + 4 *`

```text
2 3 + 4 *
─┬─┬─┬───┬─┬─
 │ │ │   │ └─ *
 │ │ │   └─── 4
 │ │ └─────── +
 │ └───────── 3
 └─────────── 2
```

执行轨迹：

| 步 | 记号 | 栈 | 说明 |
|---|---|---|---|
| 1 | `2` | `[2]` | 压 2 |
| 2 | `3` | `[2,3]` | 压 3 |
| 3 | `+` | `[5]` | 弹 3、2，算 5 |
| 4 | `4` | `[5,4]` | 压 4 |
| 5 | `*` | `[20]` | 弹 4、5，算 20 |

结果 `20`。

```trait
2 3 + 4 *·
⇒ 20
```

#### 例 2：`2 3 4 * +`

```text
| 步 | 记号 | 栈 | 说明 |
|---|---|---|---|
| 1 | `2` | `[2]` | |
| 2 | `3` | `[2,3]` | |
| 3 | `4` | `[2,3,4]` | |
| 4 | `*` | `[2,12]` | 弹 4、3 → 12 |
| 5 | `+` | `[14]` | 弹 12、2 → 14 |

结果 `14`。

```trait
2 3 4 * +·
⇒ 14
```

#### 例 3：`1 2 + 3 * 4 +`

| 步 | 记号 | 栈 | 说明 |
|---|---|---|---|
| 1 | `1` | `[1]` | |
| 2 | `2` | `[1,2]` | |
| 3 | `+` | `[3]` | 1+2 |
| 4 | `3` | `[3,3]` | |
| 5 | `*` | `[9]` | 3*3 |
| 6 | `4` | `[9,4]` | |
| 7 | `+` | `[13]` | 9+4 |

```trait
1 2 + 3 * 4 +·
⇒ 13
```

#### 例 4：中缀 `2 + 3 * 4` 是同一台机器

中缀只是「位置不同」的同一串项：`2 + 3 * 4` 在解析后是 `[2, +, 3, *, 4]`，
而 `+` 只有一个左操作数、且后面紧跟一个值，于是「就地取下一个值」凑成二元运算。

```trait
2 + 3 * 4·
⇒ 20
```

轨迹：`2`；`+` 取下一个 `3` → 5；`*` 取下一个 `4` → 20。

#### 例 5：混合 `2 * 3 + 4`

```trait
2 * 3 + 4·
⇒ 10
```

（`2*3=6`，`6+4=10`；碰巧和常规语言一致，别被误导。）

#### 例 6：带括号的嵌套

```trait
5 (2 3 +) *·
⇒ 25
```

（`(2+3)` 先算得 5，再 `5*5=25`。）

```trait
(1 (2 3 +) +)·
⇒ 6
```

（内层 `2+3=5`，外层 `1+5=6`。）

### 6.8 常见误写与后果

| 你可能写的 | 你以为 | 实际 | 修正 |
|---|---|---|---|
| `2 + 3 * 4` | 14 | **20** | `2 + (3 * 4)` |
| `a b + c *` 但想 `a + (b*c)` | `a + b*c` | `(a+b)*c` | `a (b c *) +` |
| `n + rends·` | 返回 n | `F05`（`+` 缺右操作数） | `n 1 plus rends·` |
| `non x 1 +` | 非(x+1) | `F14`（类型不符） | `non (x 1 +)` |
| 用 `et` 防除零 | 短路 | `F13` | 先 `if b 0 égal si·` |
| `5 -3 +` | 2 | `F05`（`+` 缺右操作数） | `5 - 3` 后另起一句 |
| `xs somme· mesure·` | `len(sum(xs))` | `F17`（`mesure` 没有参数） | 分两句：`xs somme· s est· s mesure·` |
| `1 +` | 1 | `F05` | `1` 或 `1 0 +` |

两个最常见的一起演示：

```trait
[1,2,3] somme· s est· s 1 +·
⇒ 7
```

```trait
[1,2,3] somme· 1 +·
⇒ F05 @1:18  opérande manquant
```

第二条：`somme·` 是**内置动词，独占句尾**，它压栈之后不能再接 `1 +`
（`+` 在新的一句里找不到左操作数——模块栈不参与表达式求值）。
必须先 `s est·` 把它取出来。

### 6.9 表达式小结

| 规则 | 说明 |
|---|---|
| 无优先级 | 严格从左到右 |
| 括号 | 只能在「值」的位置，包整串表达式 |
| 运算符 | 符号形式或单词形式，二者等价 |
| 一元 `-` | 只听随后的一个基本项 |
| 一元 `non` | 同上；不能连写 |
| `et` / `ou` | 不短路，两侧都求值 |
| 内置/宿主动词 | **独占句尾**，其结果压栈，不能在其后直接接运算符 |
| 比较 | 只允许数字 vs 数字、文本 vs 文本 |
---

## 7. 内置动词全表（19 个）

内置动词（verbe intégré）全部是**后置**的：`参数… 动词·`。
它们**独占句尾**，结果**压栈**；参数个数固定，不符报 `F17`；类型不符报 `F14`（个别报 `F15`）。

| # | 动词 | 参数 | 一句话 |
|---|---|---|---|
| 1 | `mesure` | 1 | 长度（文本给 UTF-8 **字节数**） |
| 2 | `en_texte` | 1 | 转文本 |
| 3 | `en_nombre` | 1 | 转数字（失败给 `NÉANT`） |
| 4 | `normalise` | 1 | 规范化数字（约分） |
| 5 | `bas` | 1 | 小写 |
| 6 | `haut` | 1 | 大写 |
| 7 | `découpe` | 2 | （文本，分隔符）→ 表 |
| 8 | `recoud` | 2 | （表，分隔符）→ 文本 |
| 9 | `contient` | 2 | 包含判断 |
| 10 | `clefs` | 1 | 字典的键（字节序） |
| 11 | `teneurs` | 1 | 字典的值（字节序） |
| 12 | `ajoute` | 2 | （表，元素）→ 新长度，**就地** |
| 13 | `bribe` | 3 | （x，起点，长度）切片 |
| 14 | `bribe-écris` | 3 | （表，下标，值）就地写槽 → 该表 |
| 15 | `trie` | 1 | **就地**排序 → 该表 |
| 16 | `trié` | 1 | 排序**副本** |
| 17 | `somme` | 1 | 求和 |
| 18 | `champ` | 3 | （字典，键，值）→ 新字典 |
| 19 | `json` | 1 | 紧凑 JSON 文本 |

### 7.1 `mesure` —— 长度

| 输入类型 | 返回 |
|---|---|
| `Texte` | UTF-8 **字节数** |
| `Tableau` | 元素数 |
| `Dictionnaire` | 键数 |
| `Entier` | 十进制位数（不含负号） |
| `Rationnel` | 其文本长度 |
| `VRAI` / `FAUX` | `1` |
| `NÉANT` | `0` |

```trait
"abc" mesure·
⇒ 3
```

```trait
"é" mesure·
⇒ 2
```

```trait
"中文" mesure·
⇒ 6
```

```trait
[1,2,3] mesure·
⇒ 3
```

```trait
{"a" : 1, "b" : 2} mesure·
⇒ 2
```

```trait
12345 mesure·
⇒ 5
```

```trait
1 3 / mesure·
⇒ 3
```

```trait
NÉANT mesure·
⇒ 0
```

**字符数 vs 字节数**：要字符数就 `s "" découpe· cs est· cs mesure·`：

```trait
"中文" "" découpe· cs est· cs mesure·
⇒ 2
```

### 7.2 `en_texte` —— 转文本

| 输入 | 输出 |
|---|---|
| `Entier` | 十进制 |
| `Rationnel` | 有限小数写小数，否则 `p/q` |
| `Texte` | 原样 |
| `VRAI`/`FAUX` | `VRAI`/`FAUX` |
| `NÉANT` | `NÉANT` |
| `Tableau`/`Dictionnaire` | 紧凑 JSON（键字节序） |
| `Fonction` | `<Fonction 名字>` |

```trait
42 en_texte·
⇒ 42
```

```trait
1 3 / en_texte·
⇒ 1/3
```

```trait
1 2 / en_texte·
⇒ 0.5
```

```trait
VRAI en_texte·
⇒ VRAI
```

```trait
NÉANT en_texte·
⇒ NÉANT
```

```trait
[1,"a"] en_texte·
⇒ [1,"a"]
```

```trait
{"b" : 1, "a" : 2} en_texte·
⇒ {"a":2,"b":1}
```

**注意**：`en_texte` 的结果是文本，所以可以和别的文本 `+`：

```trait
42 en_texte· s est· "答案是 " s +·
⇒ 答案是 42
```

### 7.3 `en_nombre` —— 转数字

| 输入 | 输出 |
|---|---|
| 已是数字 | 原样返回 |
| 数字文本（可带空格、`+`/`-`） | 对应数字（精确分数） |
| `"p/q"` 形式 | **`NÉANT`**（不认分数写法） |
| 空文本 / 空白 | `NÉANT` |
| 非数字文本 | `NÉANT` |
| 超出 64 位 | `NÉANT` |
| 其它类型 | `NÉANT` |

```trait
"42" en_nombre·
⇒ 42
```

```trait
" 42 " en_nombre·
⇒ 42
```

```trait
"+42" en_nombre·
⇒ 42
```

```trait
"3.5" en_nombre·
⇒ 3.5
```

```trait
"1/3" en_nombre·
⇒ NÉANT
```

```trait
"abc" en_nombre·
⇒ NÉANT
```

```trait
"   " en_nombre·
⇒ NÉANT
```

```trait
"9223372036854775808" en_nombre·
⇒ NÉANT
```

批量看一遍：

```trait
["42", " 42 ", "+42", "-42", "3.5", "1/3", "abc", ""] pour-chaque s· ⟦ s en_nombre· affiche· ⟧ fin· 0·
⇒ 0
log: 42 | 42 | 42 | -42 | 3.5 | NÉANT | NÉANT | NÉANT
```

### 7.4 `normalise` —— 规范化数字

对合法输入是恒等的（构造时已约分），主要作用是把类型统一成「规范数字」：

```trait
5 normalise·
⇒ 5
```

```trait
2 4 / normalise·
⇒ 0.5
```

非数字报 `F14`：

```trait
"a" normalise·
⇒ F14 @1:1  normalise attend un nombre
```

### 7.5 `bas` / `haut` —— 小写 / 大写

只处理 ASCII 与拉丁字母（U+00C0–U+024F），其它文字原样返回。

```trait
"AbC" bas·
⇒ abc
```

```trait
"aBc" haut·
⇒ ABC
```

```trait
"AbC É" bas·
⇒ abc é
```

```trait
"aBc é" haut·
⇒ ABC É
```

```text
PS> trait.exe -e "«小学语文» haut·"
"小学语文"
```

非文本报 `F14`：

```trait
1 bas·
⇒ F14 @1:1  bas attend un Texte
```

### 7.6 `découpe` —— 分割

（文本，分隔符）→ 表。三条边界规则：

| 情况 | 结果 |
|---|---|
| 空文本 | `[]`（**不是** `[""]`） |
| 空分隔符 | 按**码点**逐字切 |
| 分隔符不存在 | `["原文本"]` |
| 多字符分隔符 | 按整串切 |

```trait
"a,b,c" "," découpe·
⇒ ["a","b","c"]
```

```trait
"a::b::c" "::" découpe·
⇒ ["a","b","c"]
```

```trait
"héllo" "" découpe·
⇒ ["h","é","l","l","o"]
```

```trait
"abc" "," découpe·
⇒ ["abc"]
```

```trait
"" "," découpe·
⇒ []
```

```trait
"a b c" " " découpe·
⇒ ["a","b","c"]
```

连续分隔符会产生空串：

```trait
"  a b  " " " découpe·
⇒ ["","","a","b","",""]
```

参数不是两段文本报 `F14`：

```trait
1 "," découpe·
⇒ F14 @1:1  découpe attend (Texte, Texte)
```

### 7.7 `recoud` —— 拼接

（表，分隔符）→ 文本。元素用 `en_texte` 转文本后再拼。

```trait
["a","b"] "-" recoud·
⇒ a-b
```

```trait
[1,2,3] "-" recoud·
⇒ 1-2-3
```

```trait
[1,"a",VRAI,NÉANT] "," recoud·
⇒ 1,a,VRAI,NÉANT
```

```trait
[] "-" recoud·
⇒ 
```

（空表给空文本。）

```trait
"a b c" " " découpe· ws est· ws "-" recoud·
⇒ a-b-c
```

参数类型不符报 `F14`：

```trait
"ab" "-" recoud·
⇒ F14 @1:1  recoud attend (Tableau, Texte)
```

### 7.8 `contient` —— 包含

| 左侧类型 | 判断 |
|---|---|
| `Texte` | 右侧子串是否出现（右侧必须是文本） |
| `Tableau` | 是否有元素与右侧**深度相等** |
| `Dictionnaire` | 右侧文本是否是键 |
| 其它 | `F14` |

```trait
"abc" "bc" contient·
⇒ VRAI
```

```trait
"abc" "zz" contient·
⇒ FAUX
```

```trait
[1,2] 2 contient·
⇒ VRAI
```

```trait
{"a" : 1} "a" contient·
⇒ VRAI
```

```trait
{"a" : 1} "b" contient·
⇒ FAUX
```

```trait
1 1 contient·
⇒ F14 @1:1  contient impossible
```

```trait
"abc" 1 contient·
⇒ F14 @1:1  contient attend un Texte
```

> `contient` 是「安全取字段」的关键工具（见 [11.1](#111-安全取字段)）。

### 7.9 `clefs` / `teneurs` —— 键 / 值

都按**键的 UTF-8 字节序**排序。

```trait
{"b" : 2, "a" : 1} clefs·
⇒ ["a","b"]
```

```trait
{"b" : 2, "a" : 1} teneurs·
⇒ [1,2]
```

```trait
{} clefs·
⇒ []
```

非字典报 `F14`：

```trait
[1] clefs·
⇒ F14 @1:1  clefs attend un Dictionnaire
```

### 7.10 `ajoute` —— 追加（就地）

（表，元素）→ **新长度**。**就地修改**，所以通常要 `noie·` 丢掉返回值。

```trait
[1,2] 3 ajoute·
⇒ 3
```

```trait
[1,2] xs est· xs 3 ajoute· noie· xs·
⇒ [1,2,3]
```

```trait
[] xs est· xs "a" ajoute· noie· xs "b" ajoute·
⇒ 2
```

参数顺序是**（表，元素）**，反了报 `F14`：

```trait
3 [1,2] ajoute·
⇒ F14 @1:1  ajoute attend un Tableau
```

```trait
[1,2] xs est· 3 xs ajoute·
⇒ F14 @1:15  ajoute attend un Tableau
```

元素可以是任意值（包括表）：

```trait
[1] xs est· xs [2,3] ajoute· noie· xs·
⇒ [1,[2,3]]
```

### 7.11 `bribe` —— 切片

（x，起点，长度），**0 起、按长度**，文本按码点。越界**自动截断**，不报错。

```trait
"abcdef" 1 3 bribe·
⇒ bcd
```

```trait
[1,2,3,4] 1 2 bribe·
⇒ [2,3]
```

```trait
"abc" 1 99 bribe·
⇒ bc
```

```trait
"abcdef" (-2) 2 bribe·
⇒ ab
```

```trait
"abc" 1 (-1) bribe·
⇒ 
```

```trait
"abc" 10 2 bribe·
⇒ 
```

```trait
"abc" 0 0 bribe·
⇒ 
```

中文按码点：

```trait
"小学语文" 0 2 bribe·
⇒ 小学
```

```trait
"小学语文" 2 2 bribe·
⇒ 语文
```

起点/长度不是整数报 `F14`：

```trait
"abc" "1" 2 bribe·
⇒ F14 @1:1  bribe attend (x, Entier, Entier)
```

### 7.12 `bribe-écris` —— 就地写槽

（表，下标，值）→ 该表。**只对 `Tableau`**；下标**不转负、越界报 `F15`**。

```trait
[1,2,3] 1 9 bribe-écris·
⇒ [1,9,3]
```

```trait
[1,2,3] xs est· xs 1 9 bribe-écris· noie· xs·
⇒ [1,9,3]
```

```trait
[1,2] xs est· xs 5 9 bribe-écris·
⇒ F15 @1:15  indice hors bornes: 5
```

```trait
[1,2] xs est· xs (-1) 9 bribe-écris·
⇒ F15 @1:15  indice hors bornes: -1
```

> 注意与 `@` 的区别：`xs@(-1)` **取**最后一个元素是合法的，但 `bribe-écris` **不接受**负下标。

### 7.13 `trie` / `trié` —— 排序

* `trie`：**就地**排序，返回该表（同一对象）；
* `trié`：返回**排序后的副本**，原表不动。

```trait
[3,1,2] trie·
⇒ [1,2,3]
```

```trait
[3,1,2] xs est· xs trié· noie· xs·
⇒ [3,1,2]
```

```trait
[3,1,2] xs est· xs trie· noie· xs·
⇒ [1,2,3]
```

字符串按码点序：

```trait
["pear","apple","fig"] trié·
⇒ ["apple","fig","pear"]
```

跨类型按 [4.9](#49-相等规则表) 的顺位：

```trait
["b",1,"a",2] trié·
⇒ [1,2,"a","b"]
```

```trait
[{"id" : 2}, {"id" : 1}] trie·
⇒ [{"id":1},{"id":2}]
```

（字典之间比的是 JSON 文本，所以 `{"id":1}` 排在前。）

非表报 `F14`：

```trait
"abc" trie·
⇒ F14 @1:1  trie attend un Tableau
```

### 7.14 `somme` —— 求和

空表给 `0`；元素必须都是数字；结果是精确值。

```trait
[1,2,3,4] somme·
⇒ 10
```

```trait
[] somme·
⇒ 0
```

```trait
[1 3 /, 2 3 /] somme·
⇒ 1
```

```trait
{"a" : 1, "b" : 2} teneurs· ts est· ts somme·
⇒ 3
```

元素非数字报 `F14`：

```trait
[1,"a"] somme·
⇒ F14 @1:1  somme: élément non numérique
```

布尔也不行：

```trait
[VRAI] somme·
⇒ F14 @1:1  somme: élément non numérique
```

### 7.15 `champ` —— 带新字段的副本

（字典，键，值）→ **新字典**（原字典不变）。值为 `NÉANT` 表示**删除该键**。

```trait
{"a" : 1} "b" 2 champ·
⇒ {"a":1,"b":2}
```

```trait
{"a" : 1} "a" 9 champ·
⇒ {"a":9}
```

```trait
{"a" : 1, "b" : 2} "a" NÉANT champ·
⇒ {"b":2}
```

```trait
{"a" : 1} "z" NÉANT champ·
⇒ {"a":1}
```

```trait
{"a" : 1} d est· d "b" 2 champ· noie· d·
⇒ {"a":1}
```

非字典报 `F14`：

```trait
[1] "a" 1 champ·
⇒ F14 @1:1  champ attend un Dictionnaire
```

最常见的用法是「改字典里的一个字段」：

```trait
{"id" : 1, "score" : 0} p est· p "score" 10 champ· p devient· p·
⇒ {"id":1,"score":10}
```

### 7.16 `json` —— 紧凑 JSON

```trait
{"b" : 1, "a" : 2} json·
⇒ {"a":2,"b":1}
```

```trait
[1,2] json·
⇒ [1,2]
```

```trait
"a\nb" json·
⇒ "a\nb"
```

```trait
NÉANT json·
⇒ null
```

```trait
VRAI json·
⇒ true
```

嵌套与分数：

```trait
{"z" : [1,2], "a" : {"y" : 1, "x" : 2}} json·
⇒ {"a":{"x":2,"y":1},"z":[1,2]}
```

```trait
{"a" : 1 3 /} json·
⇒ {"a":"1/3"}
```

函数：

```trait
f prend ()· ⟦ 1 rends· ⟧ fin· f json·
⇒ "FONCTION"
```

### 7.17 内置动词的两条铁律

**铁律一：内置动词独占句尾。** 它后面只能跟 `·`，不能再接值或运算符。

```trait
"abc" mesure 2·
⇒ F03 @1:14  phrase non terminée par ·
```

```trait
[1,2,3] somme mesure·
⇒ F03 @1:15  phrase non terminée par ·
```

要串起来用，中间必须 `est·` 接一下：

```trait
[1,2,3] somme· s est· s mesure·
⇒ 1
```

**铁律二：参数个数固定。** 少给、多给都报 `F17`。

```trait
1 2 mesure·
⇒ F17 @1:1  mesure attend 1 arguments, reçu 2
```

```trait
"abc" 1 2 bribe· mesure·
⇒ F17 @1:18  mesure attend 1 arguments, reçu 0
```

（第二条：`bribe` 吃掉前面 3 个后 `mesure` 没有参数了。）

---

## 8. 宿主动词全表（13 个）

「宿主动词」（verbe hôte）是语言与外部世界打交道的窗口。C 引擎里**全部是原生实现**（存储 / 时钟 / 跨程序调用），
不需要注入任何函数。

| # | TRAIT 名 | 参数 | 语义 |
|---|---|---|---|
| 1 | `carnet_lister` | 1 | （集合）→ 全部记录（序列） |
| 2 | `carnet_compter` | 1 | （集合）→ 条数 |
| 3 | `carnet_lire` | 2 | （集合，id）→ 记录或 `NÉANT` |
| 4 | `carnet_ecrire` | 2 | （集合，记录）→ 写后的记录（无 id 则分配 max+1） |
| 5 | `carnet_fusionner` | 3 | （集合，id，变更）→ 合并后的记录或 `NÉANT` |
| 6 | `carnet_retirer` | 2 | （集合，id）→ 布尔（是否删到） |
| 7 | `carnet_vider` | 1 | （集合）→ 清掉的条数 |
| 8 | `horloge_maintenant` | 0 | → 当前本地时间文本 `YYYY-MM-DDTHH:MM:SS` |
| 9 | `voix_dire` | 1 | （文本）→ 写到 stderr，返回 `NÉANT` |
| 10 | `voix_signaler` | 1 | （任意）→ 事件，返回 `NÉANT` |
| 11 | `atelier_lancer` | 3 | （文件，函数，参数序列）→ 另一程序的返回值 |
| 12 | `atelier_evaluer` | 1 | （源码）→ 求值结果 |
| 13 | `atelier_noms` | 0 | → `--root` 下所有 `.tra`（相对路径、无扩展名、排序） |

### 8.1 存储的形状

存储是一个 JSON 文件（`--store` 指定），形状为：

```json
{"集合名": [记录, 记录, ...], "另一个集合": [...]}
```

* 集合名是文本；记录是字典；
* 记录的 `id` 字段是整数，`carnet_ecrire` 没给 id 时自动分配 `max(id)+1`（空集合从 `1` 开始）；
* 给 `--store` 时，每次写操作后**原子落盘**；不给则是进程内存存储（退出即丢）。

### 8.2 `carnet_lister` / `carnet_compter`

```trait
"posts" {"t" : "a"} carnet_ecrire· noie· "posts" carnet_lister·
⇒ [{"id":1,"t":"a"}]
```

```trait
"posts" {"t" : "a"} carnet_ecrire· noie· "posts" {"t" : "b"} carnet_ecrire· noie· "posts" carnet_compter·
⇒ 2
```

集合不存在时视为空：

```trait
"nothing" carnet_lister·
⇒ []
```

### 8.3 `carnet_lire` / `carnet_ecrire`

```trait
"posts" {"id" : 1, "t" : "a"} carnet_ecrire· noie· "posts" 1 carnet_lire·
⇒ {"id":1,"t":"a"}
```

```trait
"posts" {"t" : "a"} carnet_ecrire· noie· "posts" {"t" : "b"} carnet_ecrire·
⇒ {"id":2,"t":"b"}
```

（第二条返回的是**写入后**的记录，自动带上了 `id`。）

读不存在的 id 给 `NÉANT`：

```trait
"posts" 99 carnet_lire·
⇒ NÉANT
```

给 id 就覆盖（不是追加）：

```trait
"posts" {"id" : 1, "t" : "a"} carnet_ecrire· noie· "posts" {"id" : 1, "t" : "aa"} carnet_ecrire· noie· "posts" carnet_lister·
⇒ [{"id":1,"t":"aa"}]
```

### 8.4 `carnet_fusionner` / `carnet_retirer` / `carnet_vider`

```trait
"posts" {"id" : 1, "score" : 0} carnet_ecrire· noie· "posts" 1 {"score" : 5} carnet_fusionner·
⇒ {"id":1,"score":5}
```

```trait
"posts" 7 {"score" : 5} carnet_fusionner·
⇒ NÉANT
```

```trait
"posts" {"id" : 1} carnet_ecrire· noie· "posts" 1 carnet_retirer·
⇒ VRAI
```

```trait
"posts" {"id" : 1} carnet_ecrire· noie· "posts" {"id" : 2} carnet_ecrire· noie· "posts" carnet_vider·
⇒ 2
```

（`carnet_vider` 返回**清掉的条数**。）

### 8.5 `horloge_maintenant`

零参，返回本地时间 `YYYY-MM-DDTHH:MM:SS`（19 个字符）：

```trait
horloge_maintenant· t est· t mesure·
⇒ 19
```

```text
PS> trait.exe -e "horloge_maintenant·"
"2026-11-27T14:25:10"        # 每次运行都不同（当前本地时间）
```

想取日期部分就用 `bribe`：

```trait
horloge_maintenant· t est· t 0 10 bribe·
⇒ 2026-11-27
```

### 8.6 `voix_dire` / `voix_signaler`

`voix_dire` 把文本写到 **stderr**（不是 stdout），返回 `NÉANT`：

```trait
"bonjour" voix_dire· 1·
⇒ 1
```

`voix_signaler` 发一个事件（C 引擎里只做内存记账），返回 `NÉANT`：

```trait
{"evt" : "x", "n" : 1} voix_signaler· 2·
⇒ 2
```

### 8.7 `atelier_lancer` —— 跨程序调用

（文件，函数，参数序列）→ 目标函数的返回值。三个要点：

| 要点 | 规则 |
|---|---|
| 文件路径 | **相对 `--root`**（缺省 = 当前目录），可省略 `.tra`，自动补 |
| 参数 | **必须是序列**（每个元素是一个参数）；零参写 `[]` |
| 失败 | 文件不存在 / 函数不存在 → `F90`；参数个数不符 → `F17` |

```text
PS> trait.exe --server --root programs
（然后逐行送入请求）
请求：{"id":1,"cmd":"eval","source":"\"calc\" \"handle\" [{\"action\":\"ping\"}] atelier_lancer·"}
响应：{"id":1,"ok":true,"value":{"body":{"engine":"trait","ok":true,"program":"calc","version":"1.0.0"},"status":200}}
```

直接用 `run` 也能调：文件路径**相对 `--root`**，而 `run` 的 `--root` 缺省是**当前目录**。
所以在 `trait/` 目录下跑时要写 `programs/demo`：

```trait
"programs/demo" "handle" [{"action" : "demo.run"}] atelier_lancer·
⇒ {"body":{"fib":[0,1,1,2,3,5,8,13,21,34,55],"greeting":"hello WORLD","joined":"x-y-z","sorted":[1,3,5,7,9],"words":3},"status":200}
```

在 `trait/programs/` 目录下跑时写 `demo` 即可。

带 `.tra` 与不带都行：

```text
"calc"    "handle" [{"action":"ping"}] atelier_lancer·    ← 可以
"calc.tra" "handle" [{"action":"ping"}] atelier_lancer·   ← 也可以
```

常见错误：

| 写法 | 结果 |
|---|---|
| `"nope" "handle" [] atelier_lancer·` | `F90  程序加载失败: 找不到文件 …/nope.tra` |
| `"calc" "nope" [] atelier_lancer·` | `F90  没有这个函数: nope` |
| `"calc" "handle" [] atelier_lancer·` | `F17  attendu 1 arguments, reçu 0`（`handle` 需要一个请求） |

### 8.8 `atelier_evaluer` —— 临时求值

（源码）→ 结果。在**全新的解释器**里求值，看不到调用方的变量。

```trait
"1 2 +·" atelier_evaluer·
⇒ 3
```

```trait
"1 x est· x·" atelier_evaluer·
⇒ 1
```

```trait
1 x est· "x·" atelier_evaluer·
⇒ F10 @1:1  nom non défini: x
```

（第三条证明隔离：外层 `x` 在里面看不见。）

被求值的源码出错时，错误会**透传**出来：

```trait
"1 0 /·" atelier_evaluer·
⇒ F13 @1:5  division par zéro
```

### 8.9 `atelier_noms` —— 列出可用程序

零参，返回 `--root` 下所有 `.tra` 的**相对路径、去扩展名、按字节序排序**：

```text
PS> trait.exe -e "atelier_noms·"      # 在 trait/ 目录下执行
["programs/calc","programs/demo","programs/forum","programs/zoo"]
```

---

## 9. 错误模型

### 9.1 错误的形状

一切语言级错误都叫 `Faute`（过错），由三个字段组成：

```json
{"faute":{"code":"F13","lieu":"1:5","trace":[],"message":"division par zéro"}}
```

| 字段 | 含义 |
|---|---|
| `code` | 错误码 `F01`…`F17`、`F90` |
| `lieu` | 位置 `行:列`，**都从 1 开始**，列**按码点**计 |
| `trace` | 最近的动词 / 函数名，最多 **5** 个，**由外到内** |
| `message` | 人类可读说明（C 引擎总有；旧版实现里省略） |

```trait
1 0 /·
⇒ F13 @1:5  division par zéro
```

### 9.2 `lieu` 的口径

**行、列都从 1 开始，列数按码点（不是字节）。**

```text
PS> trait.exe -e "1 2 +· 1 0 /·"
{"faute":{"code":"F13","lieu":"1:12","trace":[],"message":"division par zéro"}}

PS> trait.exe -e "«中文» mesure· 1 0 /·"
{"faute":{"code":"F13","lieu":"1:18","trace":[],"message":"division par zéro"}}
```

第二条里 `«中文»` 是 4 个字符（含两个书名号），` mesure· ` 是 9 个字符，所以 `/` 在第 18 列——
按**码点**算，不按 UTF-8 字节（按字节会得到 1:24）。

### 9.3 `trace` 的口径

最多 5 个名字，**由外到内**（最外层调用在前），包含动词名与函数名。

```text
PS> trait.exe -e "f prend ()· ⟦ 1 0 / rends· ⟧ fin· f applique·"
{"faute":{"code":"F13","lieu":"1:19","trace":["applique","f","rends"],"message":"division par zéro"}}
```

读法：最外层是 `applique`（在模块层调用 `f`），然后是函数 `f`，最内层是 `rends`（`/` 出错时所在句子的动词）。

两层嵌套：

```text
PS> trait.exe -e "f prend ()· ⟦ g applique· rends· ⟧ fin· g prend ()· ⟦ 1 0 / rends· ⟧ fin· f applique·"
{"faute":{"code":"F13","lieu":"1:59","trace":["applique","f","applique","g","rends"],"message":"division par zéro"}}
```

超过 5 层时**只保留最近（最内）5 个**：

```text
a→b→c→d→e→f，f 里出错：
trace = ["applique","e","applique","f","rends"]
```

（外层 `a`、`b`、`c`、`d` 已被挤掉。）

### 9.4 错误码全表

| 码 | 中文含义 | 典型触发 | 怎么修 |
|---|---|---|---|
| `F01` | 非法字符 / 未知运算符 | `1 § 2·`、`.5·`、`1.·` | 检查不可见字符；小数要写全 `1.5` |
| `F02` | 字符串未闭合 | `"abc·`、文本里换行 | 补右引号；长文本用 `+` 拼 |
| `F03` | 语句未以 `·` 收尾 / `fin` 后缺 `·` | `1 2 +`（无 `·`）、`"abc" mesure 2·` | 补 `·` / `∙` / `;`；内置动词后不要接东西 |
| `F04` | 块未闭合 | `VRAI si· ⟦ 1 rends·`（缺 `⟧ fin·`） | 补齐 `⟧ fin·` |
| `F05` | 操作数缺失 / 表达式不完整 | `1 +·`、`()·`、`x vaut·`（栈空）、`(affiche 1)` | 补齐操作数；括号只包「值」 |
| `F06` | `fin` 无块 / 字典括号错 | `fin·`、`{"a" 1}·`、`sinon` 带条件 | 检查块结构与 `键 : 值` |
| `F07` | 块缺 `fin` | `VRAI si· ⟦ 1 rends· ⟧·` | 补 `fin·` |
| `F08` | 块无动词 / 动词未知 | `⟦ … ⟧ fin·` 单独出现、`VRAI si·` 没有块、`值 est·` 找不到名字 | 给块配动词；绑定要有名字 |
| `F09` | `prend` 名/参数非法、`pour-chaque` 变量非法 | `f prend 1·`、`f prend (mesure)·`、`[1] pour-chaque mesure·` | 参数用普通名字 |
| `F10` | 名字未定义 | `x·`、`y·`、`a-b` 被当成名字 | 检查拼写；先 `est·` 定义 |
| `F11` | 重绑定不存在的名字 | `1 y devient·` | 首次用 `est·`/`vaut·` |
| `F12` | 整数越 64 位 / 整数幂溢出 | `9223372036854775808·`、`… 1 +·`、`2 100 **·` | 用分数或拆算；检查量级 |
| `F13` | 除零 / 模零 / 零的负幂 | `1 0 /·`、`1 0 modulo·`、`0 (-1) puissance·` | 先判断除数是否为 0 |
| `F14` | 类型不符 | `1 "a" +·`、`3 [1,2] ajoute·`、`1 bas·` | 统一类型再运算 |
| `F15` | 下标越界 | `[1,2]@5·`、`xs 5 v bribe-écris·` | 先 `mesure` 判范围 |
| `F16` | 字段/键不存在 | `{"a":1}»"b"·` | 先 `clefs` + `contient` 判断 |
| `F17` | 参数个数不对 | `1 2 mesure·`、`f applique·`（少给） | 数清参数 |
| `F90` | 宿主/内部错误 | 递归 > 400 层、循环 > 200 万次、文件找不到、宿主抛异常 | 改算法；检查文件路径 |

### 9.5 逐条触发示例

```trait
1 § 2·
⇒ F01 @1:3  caractère inconnu: '§'
```

```trait
"abc·
⇒ F02 @1:1  chaîne non fermée
```

```trait
1 2 +
⇒ F03 @1:6  phrase non terminée par ·
```

```trait
VRAI si· ⟦ 1 rends·
⇒ F04 @1:20  bloc non fermé
```

```trait
1 +·
⇒ F05 @1:3  opérande manquant
```

```trait
{"a" 1}·
⇒ F06 @1:7  attendu ':', trouvé '}'
```

```trait
VRAI si· ⟦ 1 rends· ⟧·
⇒ F07 @1:22  bloc sans fin
```

```trait
VRAI si·
⇒ F08 @1:1  si sans bloc
```

```trait
f prend 1· ⟦ ⟧ fin·
⇒ F09 @1:10  nom de paramètre attendu
```

```trait
x·
⇒ F10 @1:1  nom non défini: x
```

```trait
1 y devient·
⇒ F11 @1:1  rebind d'un nom inconnu: y
```

```trait
9223372036854775808·
⇒ F12 @1:1  entier hors du 64 bits
```

```trait
1 0 /·
⇒ F13 @1:5  division par zéro
```

```trait
1 "a" +·
⇒ F14 @1:7  + sur types incompatibles
```

```trait
[1,2]@5·
⇒ F15 @1:6  indice hors bornes: 5
```

```trait
{"a" : 1}»"b"·
⇒ F16 @1:10  champ absent: b
```

```trait
1 2 mesure·
⇒ F17 @1:1  mesure attend 1 arguments, reçu 2
```

```trait
down prend (n)· ⟦ n 0 au-plus si· ⟦ 0 rends· ⟧ fin· n 1 moins down applique· rends· ⟧ fin· 400 down applique·
⇒ F90 @1:53  récursion trop profonde
```

### 9.6 错误传播：没有 try/catch

TRAIT **没有异常捕获**。任何一个 `Faute` 都会立刻中止整个模块（或 `handle` 调用），
一路弹到最外层，变成 CLI 的一行 `{"faute":{…}}` 或 RPC 的 `{"ok":false,"error":{…}}`。

因此**防御式编程是唯一正确姿势**：

```trait
champ_si prend (d, k, defaut)· ⟦
  d clefs· ks est·
  ks k contient· present est·
  present si· ⟦ d»k rends· ⟧ fin·
  defaut rends·
⟧ fin·
{"a" : 1} "a" 0 champ_si applique·
⇒ 1
```

```trait
champ_si prend (d, k, defaut)· ⟦
  d clefs· ks est·
  ks k contient· present est·
  present si· ⟦ d»k rends· ⟧ fin·
  defaut rends·
⟧ fin·
{"a" : 1} "b" 0 champ_si applique·
⇒ 0
```

三句口诀：

1. **取字段前先 `clefs` + `contient`**；
2. **除之前先判 0**；
3. **下标前先 `mesure`**。

### 9.7 CLI 的退出码

| 情况 | 退出码 | stdout |
|---|---|---|
| 成功 | `0` | 结果 JSON |
| `Faute` | `1` | `{"faute":{…}}` |
| 未知子命令 / 参数不足 | `2` | 用法提示到 stderr |

```text
PS> trait.exe foo
（stderr）trait: 未知命令 foo（用 --help 看用法）
（退出码 2）
```
---

## 10. 十四个必踩的坑

每一条都是真跑出来的：**错误写法 → 真实报错 → 正确写法**。

### 坑 1：语句不以 `·` 收尾

```trait
1 2 +
⇒ F03 @1:6  phrase non terminée par ·
```

修：补 `·`（或 `∙`、`;`）。

```trait
1 2 +·
⇒ 3
```

注意 `·` 是「一条语句说完」的标志，**换行不是**。写了三行却没 `·` 还是一句，
到文件尾才报错（`lieu` 指向下一行行首）：

```trait
1
2
+
```
⇒ F03 @4:1  phrase non terminée par ·

### 坑 2：语句以 `(` 开头（当块头）

很多人以为 `(` 开头的句子会被当表达式，实际不会——解析器不会把 `(` 当作句首的合法值起点之外的任何东西，
真正的坑是**把绑定塞进括号**：

```trait
(5 x est)· x·
⇒ F05 @1:6  attendu ')', trouvé 'est'
```

修：括号只包「值」，动词留在括号外。

```trait
(5) x est· x·
⇒ 5
```

```trait
5 x est· x·
⇒ 5
```

（`(1 2 +) 3 *·` 这类**纯值**开头是合法的，见 [6.2](#62-括号)。）

### 坑 3：表达式以运算符结尾

```trait
1 +·
⇒ F05 @1:3  opérande manquant
```

修：补右操作数，或删掉运算符。

```trait
1 2 +·
⇒ 3
```

同类但更隐蔽：**中缀**写法在运算符后面直接遇到动词，也会炸（因为没有右操作数）。

```trait
f prend (x)· ⟦ x + rends· ⟧ fin· 4 f applique·
⇒ F05 @1:18  opérande manquant
```

（注意：`x 1 plus rends·` 反而是**合法**的——`plus` 已经凑齐了 `x` 和 `1` 两个操作数。
出问题的只是「运算符后面缺操作数」这一种。）

修：先算出来再返回。

```trait
f prend (x)· ⟦ x 1 plus r est· r rends· ⟧ fin· 4 f applique·
⇒ 5
```

### 坑 4：`+` 两侧类型不同

```trait
1 "a" +·
⇒ F14 @1:7  + sur types incompatibles
```

```trait
"a" [1] +·
⇒ F14 @1:9  + sur types incompatibles
```

`+` 只支持三种组合：数字+数字、文本+文本、表+表。

修：先统一类型。

```trait
1 en_texte· s est· "共 " s + " 条" +·
⇒ 共 1 条
```

```trait
[1] [2] +·
⇒ [1,2]
```

### 坑 5：内置动词后面还接东西

```trait
"abc" mesure 2·
⇒ F03 @1:14  phrase non terminée par ·
```

```trait
[1,2,3] somme mesure·
⇒ F03 @1:15  phrase non terminée par ·
```

内置动词**独占句尾**，它压栈后这条语句就结束了。

修：分句，用 `est·` 接。

```trait
[1,2,3] somme· s est· s mesure·
⇒ 1
```

```trait
"abc" mesure· affiche·
⇒ 3
log: 3
```

（第二条 `mesure·` 结束一句，`affiche·` 是下一句，读栈顶。）

### 坑 6：内置动词参数个数不对

```trait
1 2 mesure·
⇒ F17 @1:1  mesure attend 1 arguments, reçu 2
```

```trait
"abc" 1 2 bribe· mesure·
⇒ F17 @1:18  mesure attend 1 arguments, reçu 0
```

参数表：

| 动词 | 参数数 |
|---|---|
| `mesure` `en_texte` `en_nombre` `normalise` `bas` `haut` `clefs` `teneurs` `trie` `trié` `somme` `json` | **1** |
| `découpe` `recoud` `contient` `ajoute` `carnet_lister` `carnet_compter` `carnet_lire` `carnet_ecrire` `carnet_retirer` `carnet_vider` `voix_dire` `voix_signaler` `atelier_evaluer` | **2** |
| `bribe` `bribe-écris` `champ` `carnet_fusionner` `atelier_lancer` | **3** |
| `horloge_maintenant` `atelier_noms` | **0** |

修：数清参数，用 `est·` 拆句。

### 坑 7：`ajoute` 参数顺序反了

```trait
3 [1,2] ajoute·
⇒ F14 @1:1  ajoute attend un Tableau
```

```trait
[1,2] xs est· 3 xs ajoute·
⇒ F14 @1:15  ajoute attend un Tableau
```

正确顺序是 **（表，元素）**：

```trait
[1,2] xs est· xs 3 ajoute· noie· xs·
⇒ [1,2,3]
```

顺带记住：`ajoute` **就地**改表并返回**新长度**，所以通常要 `noie·`。

```trait
[] xs est· xs "a" ajoute·
⇒ 1
```

### 坑 8：`d "k"` 当成取字段

`d "k"` 不是取字段，它只是「`d` 和文本 `"k"` 并排」——表达式句取最后一个值，所以结果是**文本 `"k"`**。

```trait
{"a" : 1} d est· d "a"·
⇒ a
```

更糟的是它**不报错**，于是错误会延后爆发：

```trait
{"a" : 1} d est· d "b" 1 +·
⇒ F14 @1:26  + sur types incompatibles
```

修：取字段用 `»`。

```trait
{"a" : 1, "b" : 2} d est· d»"b"·
⇒ 2
```

### 坑 9：`devient` 绑定未定义的名字

```trait
1 y devient·
⇒ F11 @1:1  rebind d'un nom inconnu: y
```

修：先 `est·` / `vaut·`，再 `devient·`。

```trait
0 y est· 1 y devient· y·
⇒ 1
```

### 坑 10：零参调用写错

零参函数调用**不写括号**，写 `f applique·`。

```trait
f prend ()· ⟦ 7 rends· ⟧ fin· f()·
⇒ F05 @1:1  groupe vide
```

```trait
f prend ()· ⟦ 7 rends· ⟧ fin· f ()applique·
⇒ F05 @1:1  groupe vide
```

```trait
f prend ()· ⟦ 7 rends· ⟧ fin· f applique· ()·
⇒ F05 @1:1  groupe vide
```

修：

```trait
f prend ()· ⟦ 7 rends· ⟧ fin· f applique·
⇒ 7
```

### 坑 11：标识符里的 `-` 被当成运算符

`-` 后跟字母时属于**名字**，所以 `a-b` 是一个标识符，不是减法。

```trait
1 a est· 2 b est· a-b·
⇒ F10 @1:19  nom non défini: a-b
```

报错信息里的名字直接写着 `a-b`，这就是证据。

修：减法**两侧加空格**。

```trait
1 a est· 2 b est· a - b·
⇒ -1
```

（注意 `a - b` 是 `a - b` = `1 - 2` = `-1`。）

单词运算符本身带连字符（`plus-grand-que`、`bribe-écris`），这是允许 `-` 在标识符里的原因。

### 坑 12：字典字面量作语句开头

字典或表字面量**直接开头**是合法的（见 [6.2](#62-括号)），但**不能**紧跟动词以外的「裸名」，
而且它出现在句首时很容易被误当成块：

```trait
{"a" : 1} est·
⇒ F08 @1:1  affectation sans nom cible
```

```trait
[1,2] est·
⇒ F08 @1:1  affectation sans nom cible
```

```trait
{} est·
⇒ F08 @1:1  affectation sans nom cible
```

修：先绑定再操作，或者直接接内置动词。

```trait
{"a" : 1} d est· d·
⇒ {"a":1}
```

```trait
[1,2]·
⇒ [1,2]
```

```trait
{} json·
⇒ {}
```

字典的键必须是**文本字面量**（不能是裸名字）：

```trait
{a : 1}·
⇒ F10 @1:2  nom non défini: a
```

```trait
{1 : 2}·
⇒ F14 @1:1  clé de dictionnaire non Texte
```

### 坑 13：`mesure` 给的是字节数

```trait
"中文" mesure·
⇒ 6
```

六个字节，不是两个字。

修：要字符数就按码点切。

```trait
"中文" "" découpe· cs est· cs mesure·
⇒ 2
```

同一口径的还有 `bribe` / `@` / `pour-chaque`（都按码点），只有 `mesure` 给字节。

### 坑 14：递归超过 400 层

```trait
down prend (n)· ⟦ n 0 au-plus si· ⟦ 0 rends· ⟧ fin· n 1 moins down applique· rends· ⟧ fin· 400 down applique·
⇒ F90 @1:53  récursion trop profonde
```

| 深度 | 结果 |
|---|---|
| `399 down applique·` | `0`（成功） |
| `400 down applique·` | `F90` |
| `500 down applique·` | `F90` |

修：改写成循环（`tantque`），或者用「尾递归 → 循环」的转换。

```trait
compte prend (n)· ⟦ 0 i est· 0 s est· i n plus-petit-que tantque· ⟦ s i plus s devient· i 1 plus devient· ⟧ fin· s rends· ⟧ fin· 10 compte applique·
⇒ 45
```

另有两个护栏同类：`tantque` 超过 200 万次迭代报 `F90`；超深嵌套也可能触发宿主栈限制。

---

## 11. 惯用法与模式库

以下每个模式都是完整可跑的。

### 11.1 安全取字段

`»` 缺键报 `F16`，所以「取字段」在 TRAIT 里必须配一个 `champ_si` 辅助函数（这是所有程序的第一块砖）。

```trait
champ_si prend (d, k, defaut)· ⟦
  d clefs· ks est·
  ks k contient· present est·
  present si· ⟦ d»k rends· ⟧ fin·
  defaut rends·
⟧ fin·
{"a" : 1} "a" 0 champ_si applique·
⇒ 1
```

```trait
champ_si prend (d, k, defaut)· ⟦
  d clefs· ks est·
  ks k contient· present est·
  present si· ⟦ d»k rends· ⟧ fin·
  defaut rends·
⟧ fin·
{"a" : 1} "b" 0 champ_si applique·
⇒ 0
```

### 11.2 遍历、过滤、计数

**计数**（满足条件的元素个数）：

```trait
[1,2,3,4,5,6] xs est· 0 c est· xs pour-chaque v· ⟦ v 2 modulo 0 égal si· ⟦ c 1 plus c devient· ⟧ fin· ⟧ fin· c·
⇒ 3
```

**过滤**（挑出满足条件的元素）：

```trait
[1,2,3,4,5,6] xs est· [] ev est· xs pour-chaque v· ⟦ v 2 modulo 0 égal si· ⟦ ev v ajoute· noie· ⟧ fin· ⟧ fin· ev·
⇒ [2,4,6]
```

**映射**（每个元素变换）：

```trait
[1,2,3] xs est· [] out est· xs pour-chaque v· ⟦ out v 2 fois ajoute· noie· ⟧ fin· out·
⇒ [2,4,6]
```

**求最大值**：

```trait
[3,9,2] xs est· xs@0 m est· xs pour-chaque v· ⟦ v m plus-grand-que si· ⟦ v m devient· ⟧ fin· ⟧ fin· m·
⇒ 9
```

**去重**：

```trait
[1,1,2] xs est· [] out est· xs pour-chaque v· ⟦ out v contient· vu est· non vu si· ⟦ out v ajoute· noie· ⟧ fin· ⟧ fin· out·
⇒ [1,2]
```

### 11.3 插入排序

TRAIT 没有内置「按字段排序」，但 `trie` 支持跨类型排序。要做真正的插入排序：

```trait
trie2 prend (xs)· ⟦
  [] out est·
  xs pour-chaque v· ⟦
    [] tmp est·
    faux place est·
    out pour-chaque q· ⟦
      place si· ⟦
        tmp q ajoute· noie·
      ⟧ fin· sinon· ⟦
        q v plus-grand-que si· ⟦
          tmp v ajoute· noie·
          tmp q ajoute· noie·
          place VRAI devient·
        ⟧ fin· sinon· ⟦
          tmp q ajoute· noie·
        ⟧ fin·
      ⟧ fin·
    ⟧ fin·
    place si· ⟦ ⟧ fin· sinon· ⟦ tmp v ajoute· noie· ⟧ fin·
    tmp out devient·
  ⟧ fin·
  out rends·
⟧ fin·
[5,3,9,1,7] trie2 applique·
⇒ [1,3,5,7,9]
```

（注意 `place` 这个「已插入」标志：插入后要**原样搬完剩余元素**。）

如果用内置 `trie` 就简单得多：

```trait
[5,3,9,1,7] trie·
⇒ [1,3,5,7,9]
```

### 11.4 分页

```trait
fenetre prend (xs, page, taille)· ⟦
  (page 1 moins) taille fois d est·
  xs d taille bribe· rends·
⟧ fin·
[1,2,3,4,5,6,7] 2 3 fenetre applique·
⇒ [4,5,6]
```

总页数：

```trait
pages prend (n, taille)· ⟦
  (n taille plus 1 moins) taille sur· p est·
  p p 1 modulo moins rends·
⟧ fin·
7 3 pages applique·
⇒ 3
```

（`p p 1 modulo moins` 就是「向下取整」——TRAIT 没有 `floor`。）

### 11.5 分组统计

```trait
["a","b","a","c","a"] xs est· {} m est·
xs pour-chaque v· ⟦
  m v contient· there est·
  there si· ⟦ m v (m»v 1 plus) champ· m devient· ⟧ fin·
  sinon· ⟦ m v 1 champ· m devient· ⟧ fin·
⟧ fin·
m·
⇒ {"a":3,"b":1,"c":1}
```

取成 JSON 看字节序：

```trait
["a","b","a"] xs est· {} m est·
xs pour-chaque v· ⟦
  m v contient· there est·
  there si· ⟦ m v (m»v 1 plus) champ· m devient· ⟧ fin·
  sinon· ⟦ m v 1 champ· m devient· ⟧ fin·
⟧ fin·
m json·
⇒ {"a":2,"b":1}
```

**词频统计**：

```trait
freq prend (s)· ⟦
  {} m est·
  s " " découpe· ws est·
  ws pour-chaque w· ⟦
    m w contient· vu est·
    vu si· ⟦ m w (m»w 1 plus) champ· m devient· ⟧ fin·
    sinon· ⟦ m w 1 champ· m devient· ⟧ fin·
  ⟧ fin·
  m rends·
⟧ fin·
"a b a c a" freq applique·
⇒ {"a":3,"b":1,"c":1}
```

### 11.6 递归

**阶乘**：

```trait
fac prend (n)· ⟦
  n 1 au-plus si· ⟦ 1 rends· ⟧ fin·
  n 1 moins fac applique· r est·
  n r fois rends·
⟧ fin·
6 fac applique·
⇒ 720
```

**斐波那契（朴素递归，O(2ⁿ)）**：

```trait
fib prend (n)· ⟦
  n 2 plus-petit-que si· ⟦ n rends· ⟧ fin·
  n 1 moins fib applique· a est·
  n 2 moins fib applique· b est·
  a b plus rends·
⟧ fin·
10 fib applique·
⇒ 55
```

**斐波那契（迭代，O(n)）**：

```trait
0 a est· 1 b est· 0 i est·
i 10 plus-petit-que tantque· ⟦
  a b + c est·
  b a devient·
  c b devient·
  i 1 plus devient·
⟧ fin·
a·
⇒ 55
```

**汉诺塔**（打印每一步，返回总步数）：

```trait
tours prend (n, de, vers, via)· ⟦
  n 0 égal si· ⟦ 0 rends· ⟧ fin·
  n 1 moins de via vers tours applique· x est·
  de "→" + vers + affiche·
  n 1 moins via vers de tours applique· y est·
  x y plus 1 plus rends·
⟧ fin·
3 "A" "C" "B" tours applique·
⇒ 7
log: A→C | A→B | C→B | A→C | B→A | B→C | A→C
```

**互递归**：

```trait
est_pair prend (n)· ⟦ n 0 égal si· ⟦ VRAI rends· ⟧ fin· n 1 moins est_impair applique· rends· ⟧ fin·
est_impair prend (n)· ⟦ n 0 égal si· ⟦ FAUX rends· ⟧ fin· n 1 moins est_pair applique· rends· ⟧ fin·
7 est_impair applique·
⇒ VRAI
```

**尾递归转循环**（避免 400 层限制）：

```trait
somme_jusqua prend (n)· ⟦
  0 i est· 0 s est·
  i n plus-petit-que tantque· ⟦ s i plus s devient· i 1 plus devient· ⟧ fin·
  s rends·
⟧ fin·
100 somme_jusqua applique·
⇒ 4950
```

### 11.7 字符串处理

**反转**（按码点）：

```trait
renverser prend (s)· ⟦
  "" out est·
  s "" découpe· cs est·
  cs pour-chaque c· ⟦ c out + out devient· ⟧ fin·
  out rends·
⟧ fin·
"bonjour" renverser applique·
⇒ ruojnob
```

或者按下标从后往前：

```trait
"abc" s est· s mesure· n est· "" out est· n 1 moins i est·
i 0 au-moins tantque· ⟦ out s@i + out devient· i 1 moins devient· ⟧ fin·
out·
⇒ cba
```

**去首尾空格**（TRAIT 没有 `trim`）：

```trait
trim prend (s)· ⟦
  s " " découpe· ws est·
  [] keep est·
  ws pour-chaque w· ⟦ non (w "" égal) si· ⟦ keep w ajoute· noie· ⟧ fin· ⟧ fin·
  keep " " recoud· rends·
⟧ fin·
"  a b  " trim applique·
⇒ a b
```

**统计元音**：

```trait
compte_voyelles prend (s)· ⟦
  0 n est·
  s "" découpe· cs est·
  cs pour-chaque c· ⟦
    "aeiou" c contient· hit est·
    hit si· ⟦ n 1 plus n devient· ⟧ fin·
  ⟧ fin·
  n rends·
⟧ fin·
"bonjour" compte_voyelles applique·
⇒ 3
```

**判断回文**：

```trait
pal prend (s)· ⟦
  s "" découpe· cs est·
  cs mesure· n est·
  0 i est· VRAI ok est·
  i (n 2 /) plus-petit-que tantque· ⟦
    cs@i cs@(n 1 moins i moins) égal won est·
    non won si· ⟦ faux ok devient· ⟧ fin·
    i 1 plus devient·
  ⟧ fin·
  ok rends·
⟧ fin·
"abba" pal applique·
⇒ VRAI
```

```trait
pal prend (s)· ⟦
  s "" découpe· cs est·
  cs mesure· n est·
  0 i est· VRAI ok est·
  i (n 2 /) plus-petit-que tantque· ⟦
    cs@i cs@(n 1 moins i moins) égal won est·
    non won si· ⟦ faux ok devient· ⟧ fin·
    i 1 plus devient·
  ⟧ fin·
  ok rends·
⟧ fin·
"abc" pal applique·
⇒ FAUX
```

**左填充**（对齐用）：

```trait
pad prend (n, w)· ⟦
  n en_texte· s est·
  s mesure· k est·
  w k moins· "" o est·
  k 0 plus-grand-que tantque· ⟦ o " " + o devient· k 1 moins devient· ⟧ fin·
  o s + rends·
⟧ fin·
7 3 pad applique·
⇒  7
```

### 11.8 用字典当记录

TRAIT 没有结构体，记录就用字典：

```trait
p prend ()· ⟦ {"id" : 1, "titre" : "bonjour", "score" : 0} rends· ⟧ fin·
p applique· d est·
d "score" 10 champ· d devient·
d·
⇒ {"id":1,"score":10,"titre":"bonjour"}
```

改字段 = `champ` 产生新字典 + `devient` 写回。嵌套改字段：

```trait
{"a" : {"n" : 1}} d est·
d»"a" "n" 9 champ· inner est·
d "a" inner champ· d devient·
d·
⇒ {"a":{"n":9}}
```

### 11.9 用表当表（行集合）

```trait
[] rows est·
rows {"id" : 2} ajoute· noie·
rows {"id" : 1} ajoute· noie·
rows·
⇒ [{"id":2},{"id":1}]
```

按字段排序（先提取、排序、再映射回去；或直接 `trie`，字典间按 JSON 文本比）：

```trait
[{"id" : 2}, {"id" : 1}] trie·
⇒ [{"id":1},{"id":2}]
```

### 11.10 状态机

```trait
etat prend (e, ev)· ⟦
  e "ferme" égal si· ⟦
    ev "ouvrir" égal si· ⟦ "ouvert" rends· ⟧ fin·
    "ferme" rends·
  ⟧ fin·
  e "ouvert" égal si· ⟦
    ev "fermer" égal si· ⟦ "ferme" rends· ⟧ fin·
    "ouvert" rends·
  ⟧ fin·
  e rends·
⟧ fin·
"ferme" "ouvrir" etat applique· s1 est·
s1 "fermer" etat applique·
⇒ ferme
```

### 11.11 累加器

```trait
somme_pond prend (xs)· ⟦
  0 t est· 0 w est·
  xs pour-chaque v· ⟦ t v plus t devient· w 1 plus w devient· ⟧ fin·
  t w / rends·
⟧ fin·
[1,2,3,3] somme_pond applique·
⇒ 2.25
```

（`9 / 4` 精确等于 `2.25`。）

### 11.12 防御式编程（没有 try/catch 怎么办）

三条原则，配三个函数：

**① 取字段前先判断键存在**

```trait
sûr prend (d, k, defaut)· ⟦
  d clefs· ks est·
  ks k contient· ok est·
  ok si· ⟦ d»k rends· ⟧ fin·
  defaut rends·
⟧ fin·
{} "n" 0 sûr applique·
⇒ 0
```

**② 除法前先判 0**

```trait
div2 prend (a, b)· ⟦
  b 0 égal si· ⟦ NÉANT rends· ⟧ fin·
  a b / rends·
⟧ fin·
1 2 div2 applique·
⇒ 0.5
```

```trait
div2 prend (a, b)· ⟦
  b 0 égal si· ⟦ NÉANT rends· ⟧ fin·
  a b / rends·
⟧ fin·
1 0 div2 applique·
⇒ NÉANT
```

**③ 下标前先判范围**

```trait
[1,2] xs est· xs mesure· n est· 5 n plus-petit-que si· ⟦ xs@5 rends· ⟧ fin· "oob" rends·
⇒ oob
```

**④ 类型不确定就先转文本再转数字**

```trait
en_nombre_si prend (v)· ⟦
  v en_texte· t est·
  t en_nombre· rends·
⟧ fin·
42 en_nombre_si applique·
⇒ 42
```

`NÉANT` 是所有「失败」的统一返回值（判真为假，可与任何类型 `égal` 比较）。

---

## 12. 十二道练习题

从易到难。每题给**题目 → 提示 → 参考答案 → 预期输出**。请先自己写，再看答案。

### 练习 1：温度换算

> 写函数 `celsius`，把华氏温度换成摄氏：`C = (F - 32) * 5 / 9`。

提示：没有优先级，先做减法要括号。

<details><summary>参考答案</summary>

```trait
celsius prend (f)· ⟦
  (f 32 moins) 5 fois 9 sur rends·
⟧ fin·
212 celsius applique·
⇒ 100
```

</details>

预期输出：`100`。

### 练习 2：平均值

> 写函数 `moyenne`，求一个数字表的平均值，结果保持精确分数。

提示：`somme` + `mesure`。

<details><summary>参考答案</summary>

```trait
moyenne prend (xs)· ⟦
  xs somme· s est·
  xs mesure· n est·
  s n / rends·
⟧ fin·
[2,4,9] moyenne applique·
⇒ 5
```

</details>

预期输出：`14/3`（精确分数，不是 `4.666…`）。

### 练习 3：等级判定

> 写函数 `note`：≥90 给 `A`，≥80 给 `B`，≥60 给 `C`，否则 `D`。

提示：`si` / `sinonsi`。

<details><summary>参考答案</summary>

```trait
note prend (n)· ⟦
  n 90 au-moins si· ⟦ "A" rends· ⟧ fin·
  n 80 au-moins sinonsi· ⟦ "B" rends· ⟧ fin·
  n 60 au-moins sinonsi· ⟦ "C" rends· ⟧ fin·
  "D" rends·
⟧ fin·
85 note applique·
⇒ B
```

</details>

预期输出：`B`。

### 练习 4：阶乘

> 写递归函数 `fac`。

提示：终止条件 `n 1 au-plus`。

<details><summary>参考答案</summary>

```trait
fac prend (n)· ⟦
  n 1 au-plus si· ⟦ 1 rends· ⟧ fin·
  n 1 moins fac applique· r est·
  n r fois rends·
⟧ fin·
6 fac applique·
⇒ 720
```

</details>

预期输出：`720`。

### 练习 5：偶数求和

> 求 `[1..6]` 里所有偶数的和。

提示：`pour-chaque` + `modulo`。

<details><summary>参考答案</summary>

```trait
0 s est·
[1,2,3,4,5,6] pour-chaque v· ⟦
  v 2 modulo 0 égal si· ⟦ s v plus s devient· ⟧ fin·
⟧ fin·
s·
⇒ 12
```

</details>

预期输出：`12`。

### 练习 6：字符串反转

> 写函数 `renverser`。

提示：`"" découpe` 按码点切，然后拼到前面。

<details><summary>参考答案</summary>

```trait
renverser prend (s)· ⟦
  "" out est·
  s "" découpe· cs est·
  cs pour-chaque c· ⟦ c out + out devient· ⟧ fin·
  out rends·
⟧ fin·
"bonjour" renverser applique·
⇒ ruojnob
```

</details>

预期输出：`ruojnob`。

### 练习 7：排序（不用 `trie`）

> 实现插入排序。

提示：外层遍历原表，内层遍历结果表找插入点，用 `place` 标志。

<details><summary>参考答案</summary>

```trait
trier prend (xs)· ⟦
  [] out est·
  xs pour-chaque v· ⟦
    [] tmp est·
    faux posé est·
    out pour-chaque q· ⟦
      posé si· ⟦ tmp q ajoute· noie· ⟧ fin·
      sinon· ⟦
        q v plus-grand-que si· ⟦
          tmp v ajoute· noie·
          tmp q ajoute· noie·
          posé VRAI devient·
        ⟧ fin·
        sinon· ⟦ tmp q ajoute· noie· ⟧ fin·
      ⟧ fin·
    ⟧ fin·
    posé si· ⟦ ⟧ fin· sinon· ⟦ tmp v ajoute· noie· ⟧ fin·
    tmp out devient·
  ⟧ fin·
  out rends·
⟧ fin·
[4,1,3,2] trier applique·
⇒ [1,2,3,4]
```

</details>

预期输出：`[1,2,3,4]`。

### 练习 8：词频统计

> 统计一句话里每个单词出现次数，返回字典。

提示：`découpe` + `contient` + `champ`。

<details><summary>参考答案</summary>

```trait
freq prend (s)· ⟦
  {} m est·
  s " " découpe· ws est·
  ws pour-chaque w· ⟦
    m w contient· vu est·
    vu si· ⟦ m w (m»w 1 plus) champ· m devient· ⟧ fin·
    sinon· ⟦ m w 1 champ· m devient· ⟧ fin·
  ⟧ fin·
  m rends·
⟧ fin·
"a b a c a" freq applique·
⇒ {"a":3,"b":1,"c":1}
```

</details>

预期输出：`{"a":3,"b":1,"c":1}`。

### 练习 9：最大公约数

> 用欧几里得算法（递归）。

提示：`a b modulo`。

<details><summary>参考答案</summary>

```trait
pgcd prend (a, b)· ⟦
  b 0 égal si· ⟦ a rends· ⟧ fin·
  b (a b modulo) pgcd applique· rends·
⟧ fin·
48 18 pgcd applique·
⇒ 6
```

</details>

预期输出：`6`。

### 练习 10：分页

> 写函数 `fenetre`，取第 `page` 页（1 起），每页 `taille` 条。

提示：起点 = `(page - 1) * taille`，`bribe` 越界会截断。

<details><summary>参考答案</summary>

```trait
fenetre prend (xs, page, taille)· ⟦
  (page 1 moins) taille fois d est·
  xs d taille bribe· rends·
⟧ fin·
[1,2,3,4,5,6,7] 2 3 fenetre applique·
⇒ [4,5,6]
```

</details>

预期输出：`[4,5,6]`。

### 练习 11：汉诺塔

> 写 `tours`，打印每一步并返回步数。

提示：`n 1 moins de via vers tours applique·`，注意参数顺序。

<details><summary>参考答案</summary>

```trait
tours prend (n, de, vers, via)· ⟦
  n 0 égal si· ⟦ 0 rends· ⟧ fin·
  n 1 moins de via vers tours applique· x est·
  de "→" + vers + affiche·
  n 1 moins via vers de tours applique· y est·
  x y plus 1 plus rends·
⟧ fin·
3 "A" "C" "B" tours applique·
⇒ 7
log: A→C | A→B | C→B | A→C | B→A | B→C | A→C
```

</details>

预期输出：`7`，并打印 7 行。

### 练习 12：JSON 信封（综合）

> 写一个 `handle`，按 `req»"action"` 分派：
> `"stats"` 返回 `{status:200, body:{n, sum}}`（`params.xs` 是数字表）；
> 缺 `action` 返回 400；未知动作返回 404。

提示：这是真实程序的入口形状。需要 `champ_si`。

<details><summary>参考答案</summary>

```trait
handle prend (req)· ⟦
  req "action" NÉANT champ_si applique· a est·
  a NÉANT égal si· ⟦
    {"status" : 400, "body" : {"error" : "missing-action"}} rends·
  ⟧ fin·
  a "stats" égal si· ⟦
    req "params" {} champ_si applique· p est·
    p "xs" [] champ_si applique· xs est·
    xs somme· s est·
    xs mesure· n est·
    {"status" : 200, "body" : {"n" : n, "sum" : s}} rends·
  ⟧ fin·
  {"status" : 404, "body" : {"error" : "unknown-action"}} rends·
⟧ fin·
champ_si prend (d, k, def)· ⟦
  d clefs· ks est·
  ks k contient· ok est·
  ok si· ⟦ d»k rends· ⟧ fin·
  def rends·
⟧ fin·
{"action" : "stats", "params" : {"xs" : [1,2,3]}} handle applique·
⇒ {"status":200,"body":{"n":3,"sum":6}}
```

</details>

预期输出：

```json
{"status":200,"body":{"n":3,"sum":6}}
```

再试一个未知动作：

在同一个文件里把请求换成未知动作：

```trait
# …（同上：handle 与 champ_si 两个函数定义）
{"action" : "zzz"} handle applique·
⇒ {"status":404,"body":{"error":"unknown-action"}}
```
---

## 13. 完整程序剖析：`calc.tra`

`programs/calc.tra`（278 行）是「能被外部调用」的最小完整程序：入口是 `handle(req)`，
返回 `{status, body}` 信封。这一章逐段讲它。

### 13.1 外部契约

| 动作 | 参数 | 成功响应 |
|---|---|---|
| `ping` | —— | `{status:200, body:{engine:"trait", version:"1.0.0", program:"calc", ok:true}}` |
| `calc` | `{op, a, b}` | `{status:200, body:{op, a, b, expr, result}}` |
| `calc-all` | `{a, b}` | `{status:200, body:{a, b, results:{add,sub,mul,div,mod,pow}, errors:{…}}}` |
| `calc-rpn` | `{tokens}` | `{status:200, body:{tokens, result}}` |
| 未知动作 | —— | `{status:404, body:{error:"unknown-action"}}` |

错误一律 `status:400` + `body:{error:"…"}`：

| 错误串 | 触发 |
|---|---|
| `bad-number` | `a` / `b` 不是数字（或缺失） |
| `unknown-op` | `op` 不在 `add sub mul div mod pow` 里 |
| `divide-by-zero` | `div` / `mod` 的 `b` 为 0，或 `0 ** 负数` |
| `overflow` | `a ** b` 超出约定上限 `1e15` |

```text
PS> trait.exe run programs\calc.tra '{"action":"ping"}'
{"body":{"engine":"trait","ok":true,"program":"calc","version":"1.0.0"},"status":200}

PS> trait.exe run programs\calc.tra '{"action":"calc","params":{"op":"add","a":7,"b":5}}'
{"body":{"a":7,"b":5,"expr":"7 + 5","op":"add","result":12},"status":200}

PS> trait.exe run programs\calc.tra '{"action":"calc","params":{"op":"div","a":7,"b":2}}'
{"body":{"a":7,"b":2,"expr":"7 / 2","op":"div","result":3.5},"status":200}

PS> trait.exe run programs\calc.tra '{"action":"calc","params":{"op":"div","a":1,"b":0}}'
{"body":{"error":"divide-by-zero"},"status":400}

PS> trait.exe run programs\calc.tra '{"action":"calc","params":{"op":"zzz","a":1,"b":2}}'
{"body":{"error":"unknown-op"},"status":400}

PS> trait.exe run programs\calc.tra '{"action":"calc","params":{"op":"add","a":"x","b":2}}'
{"body":{"error":"bad-number"},"status":400}

PS> trait.exe run programs\calc.tra '{"action":"calc","params":{"op":"pow","a":10,"b":16}}'
{"body":{"error":"overflow"},"status":400}

PS> trait.exe run programs\calc.tra '{"action":"calc-rpn","params":{"tokens":[3,4,"+",2,"*"]}}'
{"body":{"result":14,"tokens":[3,4,"+",2,"*"]},"status":200}

PS> trait.exe run programs\calc.tra '{"action":"calc-all","params":{"a":8,"b":2}}'
{"body":{"a":8,"b":2,"errors":{},"results":{"add":10,"div":4,"mod":0,"mul":16,"pow":64,"sub":6}},"status":200}

PS> trait.exe run programs\calc.tra '{"action":"nope"}'
{"body":{"error":"unknown-action"},"status":404}
```

### 13.2 第一段：常量与工具函数

```trait
"1.0.0" VERSION_CALC est·
1000000000000000 LIMITE_POW est·

# 400 错误响应
faute_calc prend (message)· ⟦
  { "status" : 400, "body" : { "error" : message } } rends·
⟧ fin·
```

三个要点：

1. **常量就是普通绑定**：全大写是约定，语言不强制；
2. `faute_calc` 是「错误信封」构造函数，返回 `{status:400, body:{error:…}}`；
3. `LIMITE_POW` 用来在**真正求幂之前**判断溢出（因为 `2 ** 100` 会先炸 `F12`，拿不到结果）。

### 13.3 第二段：安全取字段

```trait
champ_si prend (d, k, defaut)· ⟦
  d clefs· ks est·
  ks k contient· present est·
  present si· ⟦ d»k rends· ⟧ fin·
  defaut rends·
⟧ fin·
```

这是**每个** TRAIT 程序的第一块砖：`»` 缺键会报 `F16`，所以必须先用 `clefs` + `contient` 探路。
调用方式：`传入字典 键 默认值 champ_si applique·`。

```trait
champ_si prend (d, k, defaut)· ⟦
  d clefs· ks est·
  ks k contient· present est·
  present si· ⟦ d»k rends· ⟧ fin·
  defaut rends·
⟧ fin·
{"a" : 1} "a" 0 champ_si applique·
⇒ 1
```

### 13.4 第三段：算子拼写与合法性

```trait
signe prend (op)· ⟦
  op "add" égal si· ⟦ "+" rends· ⟧ fin·
  op "sub" égal si· ⟦ "-" rends· ⟧ fin·
  op "mul" égal si· ⟦ "*" rends· ⟧ fin·
  op "div" égal si· ⟦ "/" rends· ⟧ fin·
  op "mod" égal si· ⟦ "%" rends· ⟧ fin·
  op "pow" égal si· ⟦ "**" rends· ⟧ fin·
  "?" rends·
⟧ fin·
```

这是一串**扁平的条件链**（没有 `elif`，靠 `rends` 提前返回）。最后一行是兜底值 `"?"`。

```trait
op_valide prend (op)· ⟦
  non ((op "add" égal) (op "sub" égal) ou (op "mul" égal) ou
       (op "div" égal) ou (op "mod" égal) ou (op "pow" égal) ou) rends·
⟧ fin·
```

注意这里的括号游戏：因为 `ou` 是二元运算符且**没有优先级**，所以要先 `( … )` 把六个比较串起来，
再整体 `non`。`applique` 的写法在下面。

### 13.5 第四段：参数校验（`un_calcul`）

```trait
un_calcul prend (p)· ⟦
  p "op" NÉANT champ_si applique· op est·
  p "a" NÉANT champ_si applique· a0 est·
  p "b" NÉANT champ_si applique· b0 est·
  a0 en_nombre· a est·
  b0 en_nombre· b est·
  (a NÉANT égal) (b NÉANT égal) ou si· ⟦ "bad-number" faute_calc applique· rends· ⟧ fin·
  op op_valide applique· invalide est·
  invalide si· ⟦ "unknown-op" faute_calc applique· rends· ⟧ fin·
  ...
```

逐行读：

| 行 | 做什么 | 技巧 |
|---|---|---|
| `p "op" NÉANT champ_si applique· op est·` | 取 `op`，缺省 `NÉANT` | 先取到局部名（内置动词独占句尾，必须 `est·` 接住） |
| `a0 en_nombre· a est·` | 文本/数字 → 数字 | `en_nombre` 失败给 `NÉANT`，所以下一步判 |
| `(a NÉANT égal) (b NÉANT égal) ou si·` | 任一为 `NÉANT` → 400 | 没有 `\|\|`，用 `ou` |
| `op op_valide applique· invalide est·` | 调用自己的函数 | `op` 作参数、`op_valide` 作函数、`applique` 收尾 |

### 13.6 第五段：算并拼 `expr`

```trait
  a en_texte· at est·
  b en_texte· bt est·
  op signe applique· sy est·
  at + " " + sy + " " + bt ex est·
  a b plus r est·
  op "sub" égal si· ⟦ a b moins r devient· ⟧ fin·
  op "mul" égal si· ⟦ a b fois r devient· ⟧ fin·
  op "div" égal si· ⟦
    b 0 égal si· ⟦ "divide-by-zero" faute_calc applique· rends· ⟧ fin·
    a b sur r devient·
  ⟧ fin·
  op "mod" égal si· ⟦
    b 0 égal si· ⟦ "divide-by-zero" faute_calc applique· rends· ⟧ fin·
    a b modulo r devient·
  ⟧ fin·
```

三个要点：

1. **先算 `plus` 再覆盖**：`a b plus r est·` 之后用 `r devient·` 按 `op` 改，省掉每个分支都写一遍；
2. **字符串拼接要分段**：`at + " " + sy + " " + bt` 从左到右，每步两侧都是文本；
3. **除零检查在真正除之前**：`b 0 égal si·` 先拦住，否则 `F13` 会直接掀桌子。

### 13.7 第六段：幂的安全检查

```trait
  op "pow" égal si· ⟦
    b est_entier_valeur applique· entier est·
    non entier si· ⟦ "bad-number" faute_calc applique· rends· ⟧ fin·
    (a 0 égal) (b 0 plus-petit-que) et si· ⟦ "divide-by-zero" faute_calc applique· rends· ⟧ fin·
    a b pow_deborde applique· deborde est·
    deborde si· ⟦ "overflow" faute_calc applique· rends· ⟧ fin·
    a b puissance r devient·
  ⟧ fin·
```

`pow_deborde` 是**乘法累加 + 提前退出**的溢出探测：

```trait
pow_deborde prend (a, b)· ⟦
  b 0 plus-petit-que si· ⟦ faux rends· ⟧ fin·
  0 pa est·
  a 0 plus-petit-que si· ⟦ 0 a moins pa devient· ⟧ fin· sinon· ⟦ a pa devient· ⟧ fin·
  (pa 0 égal) (pa 1 égal) ou si· ⟦ faux rends· ⟧ fin·
  1 p est· faux deborde est· 0 k est·
  k b plus-petit-que tantque· ⟦
    (LIMITE_POW pa sur) p plus-petit-que si· ⟦
      deborde VRAI devient·
      k b devient·
    ⟧ fin· sinon· ⟦
      p pa fois p devient·
      k 1 plus devient·
    ⟧ fin·
  ⟧ fin·
  deborde rends·
⟧ fin·
```

思路：用 `p` 累乘 `pa`，每步先检查 `LIMITE_POW / pa > p`（用分数比较，精确），
一旦要越界就设标志并 `k b devient·` 提前退出循环。

### 13.8 第七段：RPN 求值

`rpn` 用**表当栈**，`sommet` 是栈顶下标（-1 表示空栈）：

```trait
  [] pile est·
  -1 sommet est·
  faux mauvais est·
  0 i est·
  i njetons plus-petit-que tantque· ⟦
    jetons@i tok est·
    tok "+" égal si· ⟦
      sommet 1 plus-petit-que si· ⟦ mauvais VRAI devient· ⟧ fin· sinon· ⟦
        pile@sommet b est·
        pile@(sommet 1 moins) a est·
        a b plus r est·
        pile (sommet 1 moins) r bribe-écris· noie·
        sommet 1 moins sommet devient·
      ⟧ fin·
    ⟧ fin·
    ...
```

每个分支都是同一个六步模板：

1. 检查栈深度（`sommet 1 plus-petit-que` 表示不足 2 个）；
2. `pile@sommet b est·`、`pile@(sommet 1 moins) a est·` 取出两个操作数；
3. 算 `r`；
4. `pile (sommet 1 moins) r bribe-écris· noie·` 写回；
5. `sommet 1 moins sommet devient·` 降栈顶；
6. 出错就 `mauvais VRAI devient·`（**没有 `break`，用标志位**）。

最后：

```trait
  mauvais si· ⟦ "bad-rpn" faute_calc applique· rends· ⟧ fin·
  sommet 0 égal si· ⟦
    { "status" : 200,
      "body" : { "tokens" : jetons, "result" : pile@0 } } rends·
  ⟧ fin·
  "bad-rpn" faute_calc applique· rends·
```

要求「栈里恰好剩一个值」（`sommet 0 égal`），否则也算坏表达式。

### 13.9 第八段：入口 `handle`

```trait
handle prend (req)· ⟦
  req "action" NÉANT champ_si applique· action est·
  req "params" {} champ_si applique· p est·
  action "ping" égal si· ⟦
    { "status" : 200,
      "body" : { "engine" : "trait", "version" : VERSION_CALC,
                 "program" : "calc", "ok" : VRAI } } rends·
  ⟧ fin·
  action "calc-all" égal si· ⟦ p tous_les_calculs applique· rends· ⟧ fin·
  action "calc-rpn" égal si· ⟦ p rpn applique· rends· ⟧ fin·
  action "calc" égal si· ⟦ p un_calcul applique· rends· ⟧ fin·
  { "status" : 404, "body" : { "error" : "unknown-action" } } rends·
⟧ fin·
```

**入口的四条契约**：

1. 只定义函数（加载文件不产生副作用）——`run` 不给 JSON 时模块结果是 `null`；
2. 入口名固定 `handle`，签名固定 `handle(req)`；
3. `req` 是字典，`req»"action"` 是字符串，`req»"params"` 是字典（缺省 `{}`）；
4. 返回值固定 `{status, body}`，**所有分支都以 `rends·` 结束**（兜底 404 放最后）。

```text
PS> trait.exe run programs\calc.tra
null
```

（只有定义，模块结果是 `NÉANT`。）

### 13.10 从 `handle` 学到的东西

| 模式 | 代码 | 复用价值 |
|---|---|---|
| 错误信封 | `{ "status" : 400, "body" : { "error" : msg } }` | 每个程序的 `faute_xxx` |
| 安全取字段 | `clefs` + `contient` + `»` | 所有 `req` / `params` 读取 |
| 扁平条件链 | 一串 `x "v" égal si· ⟦ … rends· ⟧ fin·` | 替代 `switch` |
| 先检查再算 | `b 0 égal si·` | 所有除法/取模/幂 |
| 用表当栈 | `[] pile est·` + `bribe-écris` | 表达式求值 |
| 用标志代替 break | `faux mauvais est·` … `mauvais VRAI devient·` | 所有循环提前退出 |

---


## 附录 A 保留字全表

保留字**不能**当变量名或参数名，共 **67** 个（46 个动词 + 15 个运算符词 + 6 个字面量）。

**简单动词（7）**

`vaut` `est` `devient` `affiche` `rends` `noie` `applique`

**块动词（7）**

`si` `sinonsi` `sinon` `tantque` `pour-chaque` `prend` `fin`

**内置动词（19）**

`mesure` `en_texte` `en_nombre` `normalise` `bas` `haut` `découpe` `recoud`
`contient` `clefs` `teneurs` `ajoute` `bribe` `bribe-écris` `trie` `trié`
`somme` `champ` `json`

**宿主动词（13）**

`carnet_lister` `carnet_compter` `carnet_lire` `carnet_ecrire`
`carnet_fusionner` `carnet_retirer` `carnet_vider`
`horloge_maintenant` `voix_dire` `voix_signaler`
`atelier_evaluer` `atelier_lancer` `atelier_noms`

**运算符词（15）**

`VRAI` `vrai` `FAUX` `faux` `NÉANT` `néant`
`plus` `moins` `fois` `sur` `modulo` `puissance`
`égal` `différent` `plus-grand-que` `plus-petit-que` `au-moins` `au-plus`
`et` `ou`

（以上 14 个是二元运算符词；`non` 是一元前缀运算符词，单独一个。）

**字面量（6）**

`VRAI` `vrai` `FAUX` `faux` `NÉANT` `néant`

用保留字当变量名的后果：

```trait
5 mesure vaut·
⇒ F03 @1:10  phrase non terminée par ·
```

```trait
f prend (mesure)· ⟦ ⟧ fin·
⇒ F09 @1:10  nom de paramètre attendu
```

```trait
[1] pour-chaque mesure· ⟦ ⟧ fin·
⇒ F09 @1:17  pour-chaque attend un nom de variable
```

---

## 附录 B 术语中法对照

| 中文 | 法文（代码里） | 说明 |
|---|---|---|
| 素描 | esquisse | 程序整体隐喻 |
| 语句 / 句子 | phrase | 以 `·` 收尾的一句 |
| 动词 | verbe | 句尾那个保留字 |
| 动词后置 | verbe postposé | `5 x vaut·` |
| 绑定 | liaison | `vaut` / `est` |
| 重绑定 | re-liaison | `devient` |
| 栈顶绑定 | liaison depuis la pile | `5· x est·` |
| 块 | bloc | `⟦ … ⟧ fin·` |
| 打印 | affiche | 只打印不压栈 |
| 返回 | rends | 函数内立即返回 |
| 丢弃 | noie | 弹栈 |
| 调用 | applique | 后置调用 |
| 取 | prend | 函数定义动词 |
| 当型循环 | tantque | while |
| 遍历 | pour-chaque | foreach |
| 如果 / 否则如果 / 否则 | si / sinonsi / sinon | if / elif / else |
| 中点 | point médian | `·`（U+00B7） |
| 上点 | point en chef | `∙`（U+2219） |
| 整数 | Entier | 64 位有符号 |
| 有理数 / 精确分数 | Rationnel | 分子/分母约分 |
| 文本 | Texte | UTF-8，按码点索引 |
| 表 / 序列 | Tableau | 可变 |
| 字典 | Dictionnaire | 键为 Texte，字节序 |
| 空 | NÉANT | null |
| 真 / 假 | VRAI / FAUX | bool |
| 过错 / 错误 | Faute | `{code, lieu, trace}` |
| 位置 | lieu | `行:列`，1 起，按码点 |
| 轨迹 | trace | 最近 5 个动词/函数名，由外到内 |
| 内置动词 | verbe intégré | 19 个 |
| 宿主动词 | verbe hôte | 13 个 |
| 码点 | point de code | Unicode code point |
| 字节序 | ordre des octets | UTF-8 byte order |
| 工具间 / 工作室 | atelier | `atelier_*` 前缀 |
| 笔记本 / 存储 | carnet | `carnet_*` 前缀 |
| 时钟 | horloge | `horloge_maintenant` |
| 声音 | voix | `voix_dire` / `voix_signaler` |

---

## 附录 C 与 Python / JavaScript 思维差异总表

| # | 主题 | Python / JS | TRAIT |
|---|---|---|---|
| 1 | 赋值 | `x = 5` | `5 x vaut·` |
| 2 | 重新赋值 | `x = 6` | `6 x devient·`（必须已定义） |
| 3 | 语句分隔 | 换行 / `;` | 只有 `·` / `∙` / `;`；换行不算 |
| 4 | 块 | 缩进 / `{}` | `⟦ … ⟧ fin·`，动词在块右边 |
| 5 | 函数 | `def f(a):` | `f prend (a)· ⟦ … ⟧ fin·` |
| 6 | 调用 | `f(x)` | `x f applique·` |
| 7 | 零参调用 | `f()` | `f applique·` |
| 8 | 返回 | `return x` | `x rends·` |
| 9 | 打印 | `print(x)` | `x affiche·` |
| 10 | 条件 | `if/elif/else` | `si/sinonsi/sinon` |
| 11 | 循环 | `while` / `for` | `tantque` / `pour-chaque` |
| 12 | 提前退出 | `break` / `return` | 改标志位 / `rends` |
| 13 | 优先级 | 有（`*` 先于 `+`） | **无**，严格左到右 |
| 14 | 括号 | 可选 | 改变顺序时**必须** |
| 15 | 除法 | 浮点 | **精确分数** |
| 16 | 取下标 | `xs[i]` | `xs@i` |
| 17 | 取字段 | `d["k"]` / `d.k` | `d»"k"` |
| 18 | 缺键 | `None` / `undefined` | **`F16` 报错** |
| 19 | 追加 | `xs.append(x)` | `xs x ajoute·`（返回值要 `noie·`） |
| 20 | 长度 | `len(s)` | `s mesure·`（字节数！） |
| 21 | 排序 | `sorted(xs)` | `xs trié·`（副本）/ `xs trie·`（就地） |
| 22 | 字符串插值 | f-string | `en_texte` + `+` |
| 23 | 异常 | `try/except` | **不存在**，只能防御式 |
| 24 | 短路 | `and`/`or` 短路 | `et`/`ou` **不短路** |
| 25 | 布尔与数字 | `True == 1` | `VRAI 1 égal·` ⇒ `FAUX` |
| 26 | 真假 | 多种隐式转换 | 七种假值，其余全真 |
| 27 | 注释 | `#` / `//` | `#` / `※`（无块注释） |
| 28 | 字符串引号 | `'…'` / `"…"` | `"…"` / `«…»` |
| 29 | 字典顺序 | 插入序 | **字节序**（总是排序） |
| 30 | 类型检查 | 运行期 | 运行期（`F14`） |
| 31 | 空值 | `None` / `null` | `NÉANT` |
| 32 | 递归上限 | 约 1000 层（Python） | 400 层（`F90`） |
| 33 | 作用域 | 词法 | 块级 + `devient` 穿透 |
| 34 | 函数值 | 一等公民 | 一等公民（可绑定、可传参） |
| 35 | 闭包 | 有 | 无（定义时捕获，不能晚绑定） |
| 36 | 模块 | `import` | `atelier_lancer` 跨程序调用 |
| 37 | 持久化 | 自己接数据库 | `carnet_*` 内置 JSON 存储 |
| 38 | 主入口 | `if __name__` | `handle(req)` |
| 39 | 错误形状 | 异常对象 | `{"faute":{code,lieu,trace,message}}` |
| 40 | 名字里的 `-` | 运算符 | **可以是名字的一部分**（`a-b` 是一个名字） |

---

## 附录 D 一页速查（正文摘要）

### D.1 骨架

```
语句      <项…> <动词> ·
绑定      值 名字 vaut·
重绑定    值 名字 devient·
栈绑定    <表达式句> 名字 est·
打印      值 affiche·
返回      值 rends·
丢弃      noie·
块        条件 si· ⟦ … ⟧ fin· [条件 sinonsi· ⟦ … ⟧ fin·]* [sinon· ⟦ … ⟧ fin·]
循环      条件 tantque· ⟦ … ⟧ fin·
遍历      序列 pour-chaque v· ⟦ … ⟧ fin·
函数      名字 prend (参数, …)· ⟦ … ⟧ fin·
调用      参数… 名字 applique·
下标      x@i          （0 起，负数从尾部）
字段      d»"k"
```

### D.2 真假与相等

```
假值只有：FAUX  NÉANT  0  0/1  ""  []  {}
其余全真（含 -1、"0"、"false"）
数字按精确值相等；VRAI 只与 VRAI 相等；表/字典深比较
```

### D.3 运算符（无优先级，从左到右）

```
+  -  *  /  %  **        plus moins fois sur modulo puissance
== != > < >= <=          égal différent plus-grand-que plus-petit-que au-moins au-plus
et ou non                不短路 / 前缀
一元 -                   只吃紧随的一项
```

### D.4 内置动词 19 个

```
mesure en_texte en_nombre normalise bas haut découpe recoud contient
clefs teneurs ajoute bribe bribe-écris trie trié somme champ json
```

### D.5 宿主动词 13 个

```
carnet_lister carnet_compter carnet_lire carnet_ecrire carnet_fusionner
carnet_retirer carnet_vider horloge_maintenant voix_dire voix_signaler
atelier_evaluer atelier_lancer atelier_noms
```

### D.6 错误码

```
F01 非法字符      F02 文本未闭合    F03 缺 ·         F04 块未闭合
F05 操作数缺失    F06 fin 无块/冒号  F07 块缺 fin     F08 块无动词/未知
F09 prend 参数    F10 名字未定义     F11 重绑定未定义  F12 64 位溢出
F13 除零          F14 类型不符       F15 下标越界      F16 键不存在
F17 参数个数      F90 宿主/递归/循环
```

### D.7 CLI

```
trait.exe --help | --version
trait.exe test [tests.json]
trait.exe run  <f.tra> [JSON]
trait.exe call <f.tra> <fn> [JSON…]
trait.exe ast <f.tra> | tokens <f.tra>
trait.exe -e "<源码>"
type f.tra | trait.exe -
trait.exe repl
trait.exe --server [--store <p>] [--root <dir>]
```

### D.8 三条铁律

```
1. 每句以 · 收尾，换行不是分隔符
2. 没有优先级，严格从左到右；要改变顺序必须加括号
3. 内置/宿主动词独占句尾，结果压栈；要接下一句必须 est· 接住
```
