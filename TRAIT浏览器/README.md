# TRAIT 专用浏览器

一个**只认网址**的桌面窗口：地址栏 + 后退/前进/刷新/首页 + 站内导航栏 + 内容区 + 状态栏。
内容不是 HTML，而是服务端返回的一棵**文档树**，浏览器用自己的控件把它画出来。

```
┌────────────────────────────────────────────────────────────┐
│ 后退 前进 刷新 首页 │ http://127.0.0.1:7080/ziku │  前往   │
├────────────────────────────────────────────────────────────┤
│ 系统名                        │            身份 · 退出    │
│ 学习首页 生字库 词语库 …（按身份生成的导航栏）             │
├────────────────────────────────────────────────────────────┤
│                                                            │
│             页面内容（由文档树绘制成真实控件）             │
│                                                            │
├────────────────────────────────────────────────────────────┤
│ http://127.0.0.1:7080/ziku   身份 · 节点数 · 毫秒   时间   │
└────────────────────────────────────────────────────────────┘
```

## 一、它怎么工作

```
浏览器窗口  ──HTTP──▶  http://127.0.0.1:7080
                        ├── GET  /<路由>           页面 HTML（给普通浏览器）
                        ├── POST /api/render       文档树 JSON（本浏览器用这个）
                        ├── GET  /api/nav?token=…  当前身份的导航项
                        └── GET  /api/health       系统名 / 路由表 / 起始页
```

**浏览器源码里没有任何业务字样**：系统名、可用页面、起始页全部从 `/api/health` 取，
页面上的每个标题、表格、按钮都是服务端算好之后送过来的节点。

## 二、文档树节点

| 类型 | 含义 | 主要字段 |
|---|---|---|
| `ye` | 页面 | children |
| `ti` | 标题 | wenzi、ji（层级）、se |
| `duan` | 段落 | wenzi、se（色调） |
| `ka` | 卡片 | biaoti、children |
| `biao` | 表格 | tou（表头）、hang（行） |
| `lie` | 列 | children |
| `zidui` | 键值对 | jian、zhi |
| `kuang` | 输入框 | ming、tishi、zhi |
| `xiala` | 下拉框 | ming、xuanxiang、zhi |
| `anniu` | 按钮 | wenzi、dongzuo、canshu、zhu |
| `lianjie` | 链接 | wenzi、lujing |
| `ma` | 代码块 | wenzi |
| `pai` | 徽章 | wenzi、se |
| `xian` | 分隔线 | — |
| `bai` | 留白 | gao |

## 三、怎么跑

### 直接运行可执行程序

```powershell
cd D:\xinyuyan\11.11\TRAIT浏览器
.\bin\trait_browser.exe                 # 打开（自动找本地服务）
.\bin\trait_browser.exe ziku            # 直接进某个页面
.\bin\trait_browser.exe --url ziku      # 只打印网址
.\bin\trait_browser.exe --port 7081     # 指定端口
```

### 从源码运行

```powershell
cd D:\xinyuyan\11.11\TRAIT浏览器\源码
python zhu.py
python zhu.py denglu
python zhu.py --url shouye
```

### 依赖

* Python 3.8+（源码运行）
* tkinter（Python 自带）
* Pillow（只有截图功能 `--shot` 需要）

## 四、自己重新打包 exe

```powershell
cd D:\xinyuyan\11.11\TRAIT浏览器
python build_exe.py
```

产物落在 `可执行程序\trait_browser.exe`（约 29 MB，单文件，双击即用）。
打包命令用的是 PyInstaller，`--onefile --windowed`，不需要目标机装 Python。

## 五、和业务系统怎么配合

浏览器**不启动业务服务**，它只去找已经在跑的服务：

1. 先起业务系统的本地服务（`小学语文耕读\run.ps1 fuwu`，或直接 `python huajia/fuwu.py`）；
2. 再打开本浏览器，它会从 7080 起往后扫 20 个端口，找到有 `/api/health` 的服务；
3. 找不到就显示一张「访问失败」的提示页，不会崩。

两者之间只有 HTTP：换一个同协议的服务端，浏览器不用改一行代码。
