# TRAIT C 引擎测试报告

> 引擎：`源码/trait_c.c`（C11，单文件，**不依赖任何宿主**）
> 可执行程序：`可执行程序/trait.exe`（MSVC 编译，261.5 KB）
> 测试日期：2026-11-27

## 1. 编译

```powershell
cd D:\xinyuyan\11.11\TRAIT语言\build
.\build-c.ps1            # 自动找 MSVC → zig cc → gcc/clang
.\build-c.ps1 -Run       # 编完立刻跑 test
.\build-c.ps1 -Clean     # 先删旧产物
```

实测（本机）：

```
build: MSVC via D:\Microsoft Visual Studio\VC\Auxiliary\Build\vcvars64.bat
build: ok -> D:\xinyuyan\11.11\TRAIT语言\可执行程序\trait.exe (261.5 KB)
trait: 211 passed, 0 failed (total 211)
```

引擎自带 `--help` / `--version`，`--version` 输出：

```
TRAIT 3.0.0 (engine c, C11, no host)
```

## 2. 内置用例（211 条）

```
trait.exe test
```

```
1
trait: 211 passed, 0 failed (total 211)
```

用例来自 `测试/trait.tests.json`，覆盖：
字面量与转义、精确分数四则与模幂、无优先级求值、支柱绑定、块（si/sinonsi/sinon/tantque/pour-chaque）、
函数定义与后置调用、递归（阶乘 / fibonacci-like）、19 个内置动词、字典字节序、
`bribe` / `bribe-écris`、深比较、全部错误码 F01–F17。



## 3. 十二种交互方式（逐条实测）

测试脚本：`trait/tools/test_cli.py`（17 项断言，全部通过）

| # | 方式 | 命令 | 实测输出 |
|---|---|---|---|
| 1 | 帮助 | `trait.exe --help` | 打印 10 种用法与示例 |
| 2 | 版本 | `trait.exe --version` | `TRAIT 3.0.0 (engine c, C11, no host)` |
| 3 | 自测 | `trait.exe test` | `trait: 211 passed, 0 failed` |
| 4 | 跑文件 | `trait.exe run x.tra` | 模块结果（例：`3`） |
| 5 | 跑文件 + 请求 | `trait.exe run programs\calc.tra '{...}'` | `{"body":{"a":7,"b":5,"expr":"7 + 5","op":"add","result":12},"status":200}` |
| 6 | 直接调函数 | `trait.exe call programs\calc.tra handle '{"action":"ping"}'` | `{"body":{"engine":"trait","ok":true,"program":"calc","version":"1.0.0"},"status":200}` |
| 7 | 语法树 | `trait.exe ast x.tra` | 一行 JSON AST（含 `verb":"est"`） |
| 8 | 记号流 | `trait.exe tokens x.tra` | 每行一个 JSON 记号（`nombre`/`mot`/`punct`/`fin`） |
| 9 | 就地求值 | `trait.exe -e "1 2 +·"` | `3` |
| 10 | 标准输入 | `echo 3 4 *· \| trait.exe -` | `12` |
| 11 | 交互 | `trait.exe repl` | 提示符 `trait>`，结果以 `⇒` 开头 |
| 12 | 服务 | `trait.exe --server --root .` | 逐行 JSON-RPC，见下 |

### 12.1 `--server` 实测（一次会话）

请求：

```json
{"id":1,"cmd":"ping"}
{"id":2,"cmd":"eval","source":"7 2 /·"}
{"id":3,"cmd":"call","file":"programs/calc","func":"handle","arg":{"action":"calc","params":{"op":"mul","a":6,"b":7}}}
{"id":4,"cmd":"names"}
{"id":5,"cmd":"store"}
{"id":6,"cmd":"quit"}
```

响应：

```
{"id":1,"ok":true,"value":{"engine":"trait","version":"3.0.0","mode":"c"}}
{"id":2,"ok":true,"value":3.5}
{"id":3,"ok":true,"value":{"body":{"a":6,"b":7,"expr":"6 * 7","op":"mul","result":42},"status":200}}
{"id":4,"ok":true,"value":["programs/calc","programs/demo","programs/forum","programs/zoo"]}
{"id":5,"ok":true,"value":{}}
```

（`quit` 不响应，直接退出。）

### 12.2 错误路径

```
trait.exe -e "1 0 /·"
{"faute":{"code":"F13","lieu":"1:5","trace":[],"message":"division par zéro"}}
退出码 1
```

```
trait.exe -e "x·"
{"faute":{"code":"F10","lieu":"1:1","trace":[],"message":"nom non défini: x"}}
退出码 1
```

## 4. 宿主动词是 C 原生实现（无宿主注入）

| 宿主动词 | 实现位置 | 说明 |
|---|---|---|
| carnet_lister / compter / lire / ecrire / fusionner / retirer / vider | C | 进程内 JSON 存储，写后原子落盘 |
| horloge_maintenant | C | `localtime` 格式化成 `YYYY-MM-DDTHH:MM:SS` |
| voix_dire / voix_signaler | C | stderr / 事件缓冲 |
| atelier_lancer | C | 按 `--root` 解析路径、自动补 `.tra`、加载并调用 |
| atelier_evaluer / atelier_noms | C | 临时求值 / 递归列出全部 `.tra` |

实测：

```
trait.exe -e '"t" carnet_ecrire·' --store data.json      # 写入
trait.exe -e '"t" carnet_lister· mesure·' --store data.json
```

## 5. 用例覆盖范围

* `测试/trait.tests.json` 211 条：**211 passed / 0 failed**；
* 同一批程序（`programs/calc|forum|demo|zoo`）：`run` 与 `call` 输出一致；
* 同一批错误输入：错误码与位置一致。

## 6. 语义对拍记录

开发期用 654 条探针（正常程序 + 各类非法程序）逐条验证，修掉 12 处实现偏差，全部回归：

| 症状 | 修法 |
|---|---|
| `si` / `sinonsi` 缺块静默通过 | 严格区分「无 `⟦`」（F08）与「空块 `⟦ ⟧`」（合法） |
| 词法/语法期错误 `lieu` 为 `0:0` | 词法器逐轮记录行列，`err_set` 回落到「当前记号位置」 |
| 函数值转文本丢名字 | 输出 `<Fonction 名>` |
| `en_nombre` 大整数截断 | 越界返回 `NÉANT` |
| `**` 整数幂溢出回绕成 0 | 乘法前预检，报 `F12` |
| `()` 被当 `NÉANT` | 报 `F05 groupe vide` |
| `trace` 取最外 5 个 | 改取最内 5 个 |
| 列号按 UTF-8 字节 | 改按码点 |
| 空语句（连续 `·`）压栈 | 空语句不压栈 |
| `»` 被词法吞进标识符 | 单列 `»`(U+00BB) 为取字段运算符 |
| 64 位字面量溢出未报错 | `strtoll` + `ERANGE` → `F12` |
| 加法/乘法整数溢出回绕 | `overflow_add` / `overflow_mul` → `F12` |

## 7. 平台实现细节

| 项 | 做法 |
|---|---|
| Windows 命令行参数 | `GetCommandLineW` + `CommandLineToArgvW` 重建 UTF-8 |
| Windows 文件路径 | 全部走宽字符 API，支持中文目录 |
| 控制台 | `SetConsoleOutputCP(65001)` |
| 整数中间量 | 有 `__int128` 用它，MSVC 无则 `long double` 兜底 + 显式取整 |
| 内存 | 进程级解释器，值不逐次释放 |
| `trait.exe test` 首行 `1` | 某用例里 `affiche` 的正常输出，不是报错 |
| `--server` 无 `id` | 响应 `id:-1`，调用方可据此判断 |

