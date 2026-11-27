#!/usr/bin/env python3
"""chuang.py — 耕读 · 专用浏览器窗口。

一个原生桌面窗口（Python + tkinter，内容全部来自网址）：
  * 最上面一排：后退 / 前进 / 刷新 / 首页 + 地址栏（http://127.0.0.1:端口/路由）+ 前往
  * 中部：站内导航栏（按当前身份和权限生成）+ 内容区（可滚动，网页版宽度居中）
  * 最下面：状态栏

页面不是本地文件，而是**网址**：浏览器向本地服务请求
  POST /api/render   （拿文档树）
  GET  /api/nav      （拿导航）
再把文档树画成真实控件。字体统一放大，标题更大，保证看得清。

界面里只出现本系统自己的名称与页面，不出现任何语言名、框架名、演示账号或流程说明。
"""
from __future__ import annotations

import os
import sys
import time

import tkinter as tk
from tkinter import font as tkfont
from tkinter import ttk

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import wangzhi  # noqa: E402

# 这些信息全部来自服务端的 /api/health，浏览器自己不认识任何业务：
SYSTEM_TITLE = "专用浏览器"
START_ROUTE = "denglu"
MAX_NODES = 4000
ROUTES = []
ROUTE_TITLES = {}


def _load_service_info():
    """连上本地服务，取系统名、路由表、起始页。连不上就留占位值。"""
    base, info = wangzhi.find_service()
    if not base:
        return
    global SYSTEM_TITLE, START_ROUTE, ROUTES, ROUTE_TITLES
    SYSTEM_TITLE = info.get("title") or SYSTEM_TITLE
    START_ROUTE = info.get("start") or START_ROUTE
    ROUTES = list(info.get("routes") or [])
    ROUTE_TITLES = dict(info.get("titles") or {})

# 网页风格配色：浅暖纸色背景 + 白卡片 + 赭红主色（国风）
THEME = {
    "bg": "#f6f1e7",
    "panel": "#ffffff",
    "panel2": "#f1e7d6",
    "chrome": "#fbf7ef",
    "header": "#ffffff",
    "ink": "#2b2118",
    "dim": "#7a6a58",
    "line": "#e0d3bf",
    "code": "#f3ece0",
    "accent": "#a63d2f",
    "accent_soft": "#f7e3de",
    "sel": "#f0d9d2",
}

TONE = {
    "dim": "#7a6a58",
    "ok": "#2f7a52",
    "warn": "#a2641b",
    "bad": "#b3352c",
    "info": "#2f5f8a",
}

TONE_SOFT = {
    "dim": "#f2ece1",
    "ok": "#e5f3ea",
    "warn": "#fbf0dd",
    "bad": "#fbe7e5",
    "info": "#e8eef6",
}

# 字号（负值=像素，保证在不同 DPI 下也清晰）
F_TITLE = -42          # 页面大标题
F_H2 = -30             # 卡片标题 / 二级标题
F_H3 = -24
F_TEXT = -22           # 正文（大字）
F_TABLE = -21
F_SMALL = -19
F_BADGE = -19
F_NAV = -23
F_BRAND = -32


def _enable_dpi_awareness():
    if os.name != "nt":
        return
    try:
        import ctypes

        try:
            ctypes.windll.shcore.SetProcessDpiAwareness(2)
        except Exception:
            ctypes.windll.user32.SetProcessDPIAware()
    except Exception:
        pass


_enable_dpi_awareness()


class Renderer:
    """把文档树画成 tk 控件。"""

    def __init__(self, app, parent, doc, fields):
        self.app = app
        self.parent = parent
        self.fields = fields
        self.count = 0
        self.in_row = False
        self.surface = THEME["bg"]
        self.render(doc, parent)

    # -- 基础 ------------------------------------------------------------ #
    def _bg(self):
        return self.surface

    def _tone(self, name):
        return TONE.get(name or "dim", THEME["ink"])

    def _wrap(self):
        return self.app.wrap_px()

    def render(self, node, parent):
        if not isinstance(node, dict):
            return None
        ntype = node.get("type")
        method = getattr(self, "n_" + str(ntype), None)
        self.count += 1
        if self.count > MAX_NODES:
            return None
        if method is None:
            tk.Label(parent, text="未知控件：%s" % ntype, bg=TONE_SOFT["bad"],
                     fg=TONE["bad"], font=(self.app.ui, F_TEXT), anchor="w").pack(fill="x")
            return None
        return method(node, parent)

    def _children(self, node, parent):
        for child in node.get("children") or []:
            self.render(child, parent)

    # -- 各种节点 -------------------------------------------------------- #
    def n_ye(self, node, parent):
        frame = tk.Frame(parent, bg=self._bg())
        frame.pack(fill="both", expand=True, padx=34, pady=(22, 30))
        prev = self.surface
        self.surface = THEME["bg"]
        try:
            self._children(node, frame)
        finally:
            self.surface = prev
        return frame

    def n_ti(self, node, parent):
        level = node.get("ji") or 2
        size = {1: F_TITLE, 2: F_H2, 3: F_H3}.get(level, F_H2)
        colour = self._tone(node.get("se")) if node.get("se") else (
            THEME["ink"] if level <= 2 else THEME["dim"])
        lbl = tk.Label(parent, text=node.get("wenzi", ""), bg=self._bg(), fg=colour,
                       font=(self.app.ui, size, "bold"), anchor="w", justify="left")
        lbl.pack(fill="x", pady=(16 if level == 1 else 10, 4))
        return lbl

    def n_duan(self, node, parent):
        tone = node.get("se")
        lbl = tk.Label(parent, text=node.get("wenzi", ""), bg=self._bg(),
                       fg=self._tone(tone) if tone else THEME["ink"],
                       font=(self.app.ui, F_TEXT), anchor="w", justify="left",
                       wraplength=self._wrap())
        lbl.pack(fill="x", pady=(3, 3))
        return lbl

    def n_hang(self, node, parent):
        frame = tk.Frame(parent, bg=self._bg())
        frame.pack(fill="x", pady=(3, 3))
        gap = int(node.get("jianju") or 12)
        prev = self.in_row
        self.in_row = True
        try:
            for child in node.get("children") or []:
                cell = tk.Frame(frame, bg=self._bg())
                cell.pack(side="left", padx=(0, gap), anchor="n")
                self.render(child, cell)
        finally:
            self.in_row = prev
        return frame

    def n_ka(self, node, parent):
        outer = tk.Frame(parent, bg=THEME["panel"], highlightbackground=THEME["line"],
                         highlightthickness=2)
        outer.pack(fill="x", pady=(10, 14))
        inner = tk.Frame(outer, bg=THEME["panel"])
        inner.pack(fill="both", expand=True, padx=24, pady=18)
        if node.get("biaoti"):
            tk.Label(inner, text=node["biaoti"], bg=THEME["panel"], fg=THEME["accent"],
                     font=(self.app.ui, F_H2, "bold"), anchor="w").pack(fill="x", pady=(0, 10))
        body = tk.Frame(inner, bg=THEME["panel"])
        body.pack(fill="both", expand=True)
        prev = self.surface
        self.surface = THEME["panel"]
        try:
            self._children(node, body)
        finally:
            self.surface = prev
        return outer

    def n_anniu(self, node, parent):
        text = node.get("wenzi", "按钮")
        style = node.get("yangshi") or "pu"
        action = node.get("dongzuo")
        goto = node.get("quxiang")
        args = node.get("canshu")
        primary = style == "zhu"
        btn = tk.Button(
            parent, text=text,
            bg=THEME["accent"] if primary else THEME["panel2"],
            fg="#ffffff" if primary else THEME["ink"],
            activebackground="#8c3327" if primary else THEME["sel"],
            activeforeground="#ffffff" if primary else THEME["ink"],
            relief="flat", bd=0, padx=22, pady=10, cursor="hand2",
            highlightthickness=0,
            font=(self.app.ui, F_NAV, "bold" if primary else "normal"),
            command=lambda: self._fire(action, args, goto),
        )
        btn.pack(side="left", padx=(0, 10), pady=4)
        return btn

    def _fire(self, action, args, goto):
        values = {name: var.get() for name, var in self.fields.items()}
        if goto:
            self.app.goto(goto)
        else:
            self.app.on_action(action, values, args)

    def n_kuang(self, node, parent):
        name = node.get("ming")
        holder = tk.Frame(parent, bg=self._bg())
        if self.in_row:
            holder.pack(side="left", padx=(0, 14), pady=3)
        else:
            holder.pack(fill="x", pady=(5, 5))
        if node.get("biaoqian"):
            tk.Label(holder, text=node["biaoqian"], bg=self._bg(), fg=THEME["dim"],
                     font=(self.app.ui, F_SMALL), anchor="w").pack(fill="x")
        var = self.fields.get(name)
        if var is None:
            var = tk.StringVar()
            self.fields[name] = var
        value = node.get("zhi")
        if isinstance(value, str) and value != "":
            var.set(value)
        width = int(node.get("kuan") or (20 if self.in_row else 46))
        entry = tk.Entry(holder, textvariable=var, bg=THEME["panel"], fg=THEME["ink"],
                         insertbackground=THEME["accent"], relief="flat",
                         highlightbackground=THEME["line"], highlightthickness=2,
                         font=(self.app.ui, F_TEXT), width=width,
                         show="●" if node.get("mima") else "")
        entry.pack(fill="x" if not self.in_row else "none", expand=not self.in_row, ipady=7)
        entry.bind("<Return>", lambda _e: self.app.on_enter())
        return holder

    def n_xiala(self, node, parent):
        name = node.get("ming")
        holder = tk.Frame(parent, bg=self._bg())
        if self.in_row:
            holder.pack(side="left", padx=(0, 14), pady=3)
        else:
            holder.pack(fill="x", pady=(5, 5))
        if node.get("biaoqian"):
            tk.Label(holder, text=node["biaoqian"], bg=self._bg(), fg=THEME["dim"],
                     font=(self.app.ui, F_SMALL), anchor="w").pack(fill="x")
        var = self.fields.get(name)
        if var is None:
            var = tk.StringVar()
            self.fields[name] = var
        options = [str(o) for o in (node.get("xuanxiang") or [""])] or [""]
        value = node.get("zhi")
        if isinstance(value, str) and value in options:
            var.set(value)
        elif var.get() not in options:
            var.set(options[0])
        box = tk.OptionMenu(holder, var, *options)
        box.configure(bg=THEME["panel"], fg=THEME["ink"], relief="flat",
                      highlightbackground=THEME["line"], highlightthickness=2,
                      activebackground=THEME["accent_soft"], activeforeground=THEME["accent"],
                      font=(self.app.ui, F_TEXT), width=int(node.get("kuan") or 16))
        box["menu"].configure(bg=THEME["panel"], fg=THEME["ink"],
                              font=(self.app.ui, F_TEXT))
        box.pack(fill="x" if not self.in_row else "none")
        return holder

    def n_lie(self, node, parent):
        frame = tk.Frame(parent, bg=self._bg())
        frame.pack(fill="x", pady=(3, 3))
        for i, item in enumerate(node.get("tiao") or []):
            bullet = ("%d. " % (i + 1)) if node.get("youxu") else "•  "
            tk.Label(frame, text=bullet + str(item), bg=self._bg(), fg=THEME["ink"],
                     font=(self.app.ui, F_TEXT), anchor="w", justify="left",
                     wraplength=self._wrap()).pack(fill="x", pady=1)
        return frame

    def n_zidui(self, node, parent):
        frame = tk.Frame(parent, bg=self._bg())
        frame.pack(fill="x", pady=(3, 3))
        for r, pair in enumerate(node.get("tiao") or []):
            if not isinstance(pair, list) or len(pair) < 2:
                continue
            tk.Label(frame, text=str(pair[0]), bg=self._bg(), fg=THEME["dim"],
                     font=(self.app.ui, F_TABLE), anchor="w").grid(
                row=r, column=0, sticky="nw", padx=(0, 22), pady=3)
            tk.Label(frame, text=str(pair[1]), bg=self._bg(), fg=THEME["ink"],
                     font=(self.app.ui, F_TABLE), anchor="w", justify="left",
                     wraplength=max(260, self._wrap() - 260)).grid(
                row=r, column=1, sticky="nw", pady=3)
        frame.grid_columnconfigure(1, weight=1)
        return frame

    def n_biao(self, node, parent):
        frame = tk.Frame(parent, bg=THEME["panel"], highlightbackground=THEME["line"],
                         highlightthickness=2)
        frame.pack(fill="x", pady=(6, 10))
        headers = node.get("tou") or []
        for c, head in enumerate(headers):
            tk.Label(frame, text=str(head), bg=THEME["panel2"], fg=THEME["accent"],
                     font=(self.app.ui, F_TABLE, "bold"), anchor="w",
                     padx=12, pady=8).grid(row=0, column=c, sticky="we")
        for r, row in enumerate(node.get("tihang") or [], start=1):
            for c, cell in enumerate(row):
                bg = THEME["panel"] if r % 2 == 0 else "#fcfaf5"
                tk.Label(frame, text=str(cell), bg=bg, fg=THEME["ink"],
                         font=(self.app.ui, F_TABLE), anchor="w", justify="left",
                         padx=12, pady=6, wraplength=460).grid(
                    row=r, column=c, sticky="we")
        for c in range(len(headers)):
            frame.grid_columnconfigure(c, weight=1)
        return frame

    def n_ma(self, node, parent):
        lbl = tk.Label(parent, text=node.get("wenzi", ""), bg=THEME["code"],
                       fg="#4a3a2a", font=(self.app.mono, F_SMALL), anchor="w",
                       justify="left", padx=16, pady=12, wraplength=self._wrap())
        lbl.pack(fill="x", pady=(6, 8))
        return lbl

    def n_xian(self, node, parent):
        tk.Frame(parent, bg=THEME["line"], height=2).pack(fill="x", pady=12)
        return None

    def n_pai(self, node, parent):
        tone = node.get("se") or "info"
        lbl = tk.Label(parent, text=" %s " % node.get("wenzi", ""),
                       bg=TONE_SOFT.get(tone, TONE_SOFT["info"]),
                       fg=TONE.get(tone, TONE["info"]),
                       font=(self.app.ui, F_BADGE, "bold"), padx=12, pady=6)
        lbl.pack(side="left", padx=(0, 10), pady=4)
        return lbl

    def n_lianjie(self, node, parent):
        lbl = tk.Label(parent, text=node.get("wenzi", ""), bg=self._bg(),
                       fg=THEME["accent"], font=(self.app.ui, F_TEXT, "underline"),
                       cursor="hand2", anchor="w")
        lbl.pack(fill="x", pady=2)
        lbl.bind("<Button-1>", lambda _e, g=node.get("quxiang"): self.app.goto(g))
        return lbl

    def n_bai(self, node, parent):
        tk.Frame(parent, bg=self._bg(), height=int(node.get("gao") or 10)).pack(fill="x")
        return None


class Browser:
    """专用浏览器窗口：一切内容都从网址（http://127.0.0.1:端口/路由）取。"""

    def __init__(self, route=None, geometry=None):
        _load_service_info()
        self.base, _info = wangzhi.find_service()
        if route is None:
            route = START_ROUTE
        if not self.base:
            # 服务没起来：窗口照样开，内容区显示「连不上」提示页
            self.base = wangzhi.base_of(wangzhi.DEFAULT_PORT)
        self.routes = list(ROUTES)
        self.token = ""
        self.history = []
        self.index = -1
        self.route = None
        self.fields = {}
        self.last = None
        self.logs = []
        self.status_text = ""
        self.auto_home = True      # 登录成功后自动进学习首页（截图脚本可关）

        self.root = tk.Tk()
        self.root.title(SYSTEM_TITLE)
        self.root.configure(bg=THEME["bg"])
        self.ui = "Microsoft YaHei UI"
        self.mono = "Cascadia Mono"
        try:
            tkfont.Font(family=self.mono, size=12).metrics("linespace")
        except Exception:
            self.mono = "Consolas"
        if geometry:
            self.root.geometry(geometry)
        else:
            try:
                sw = self.root.winfo_screenwidth()
                sh = self.root.winfo_screenheight()
                self.root.geometry("%dx%d+0+0" % (sw, sh))
            except Exception:
                self.root.geometry("1500x960")
        self.root.minsize(1280, 820)
        self._init_style()
        self._build()
        self.goto(route, push=True)
        self.root.update()

    # -- 外观 ------------------------------------------------------------ #
    def _init_style(self):
        style = ttk.Style(self.root)
        try:
            style.theme_use("clam")
        except Exception:
            pass
        style.configure("TScrollbar", background=THEME["panel2"],
                        troughcolor=THEME["bg"], borderwidth=0,
                        arrowcolor=THEME["dim"])

    def _toolbutton(self, parent, text, command):
        btn = tk.Button(parent, text=text, bg=THEME["panel2"], fg=THEME["ink"],
                        activebackground=THEME["sel"], activeforeground=THEME["ink"],
                        relief="flat", bd=0, padx=16, pady=8, cursor="hand2",
                        font=(self.ui, F_NAV), command=command)
        btn.pack(side="left", padx=(0, 8))
        return btn

    def _build(self):
        # ---- 顶部：地址栏 ----
        top = tk.Frame(self.root, bg=THEME["chrome"], height=86)
        top.pack(fill="x")
        top.pack_propagate(False)
        nav = tk.Frame(top, bg=THEME["chrome"])
        nav.pack(side="left", padx=(16, 10), pady=14)
        self.btn_back = self._toolbutton(nav, "后退", self.back)
        self.btn_fwd = self._toolbutton(nav, "前进", self.forward)
        self.btn_reload = self._toolbutton(nav, "刷新", self.reload)
        self.btn_home = self._toolbutton(nav, "首页", lambda: self.goto(START_ROUTE))

        wrap = tk.Frame(top, bg=THEME["code"], highlightbackground=THEME["line"],
                        highlightthickness=2)
        wrap.pack(side="left", fill="x", expand=True, padx=(0, 12), pady=14)
        self.addr_var = tk.StringVar()
        self.addr = tk.Entry(wrap, textvariable=self.addr_var, bg=THEME["code"],
                             fg=THEME["ink"], insertbackground=THEME["accent"],
                             relief="flat", font=(self.mono, F_TEXT))
        self.addr.pack(fill="x", padx=14, pady=9)
        self.addr.bind("<Return>", lambda _e: self._on_address())

        go = tk.Button(top, text="前往", bg=THEME["accent"], fg="#ffffff", relief="flat",
                       bd=0, padx=24, pady=8, cursor="hand2",
                       activebackground="#8c3327", activeforeground="#ffffff",
                       font=(self.ui, F_NAV, "bold"), command=self._on_address)
        go.pack(side="left", padx=(0, 18), pady=14)
        tk.Frame(self.root, bg=THEME["line"], height=2).pack(fill="x")

        # ---- 站内导航 + 内容 ----
        main = tk.Frame(self.root, bg=THEME["bg"])
        main.pack(fill="both", expand=True)

        self.header = tk.Frame(main, bg=THEME["header"])
        self.header.pack(fill="x")
        head_top = tk.Frame(self.header, bg=THEME["header"])
        head_top.pack(fill="x", padx=(28, 28), pady=(14, 4))
        brand = tk.Frame(head_top, bg=THEME["header"])
        brand.pack(side="left")
        tk.Label(brand, text=SYSTEM_TITLE, bg=THEME["header"], fg=THEME["accent"],
                 font=(self.ui, F_BRAND, "bold"), anchor="w").pack(side="left")
        tk.Label(brand, text="本地网址 · 只读界面", bg=THEME["header"],
                 fg=THEME["dim"], font=(self.ui, F_SMALL), anchor="w").pack(
            side="left", padx=(18, 0), pady=(10, 0))
        self.account = tk.Frame(head_top, bg=THEME["header"])
        self.account.pack(side="right")

        self.nav_frame = tk.Frame(self.header, bg=THEME["header"])
        self.nav_frame.pack(fill="x", padx=(24, 24), pady=(2, 10))
        tk.Frame(main, bg=THEME["line"], height=2).pack(fill="x")

        content = tk.Frame(main, bg=THEME["bg"])
        content.pack(fill="both", expand=True)
        self.canvas = tk.Canvas(content, bg=THEME["bg"], highlightthickness=0)
        self.scroll = ttk.Scrollbar(content, orient="vertical", command=self.canvas.yview)
        self.canvas.configure(yscrollcommand=self.scroll.set)
        self.scroll.pack(side="right", fill="y")
        self.canvas.pack(side="left", fill="both", expand=True)
        self.inner = tk.Frame(self.canvas, bg=THEME["bg"])
        self.window = self.canvas.create_window((0, 0), window=self.inner, anchor="nw")
        self.inner.bind("<Configure>", self._on_inner)
        self.canvas.bind("<Configure>", self._on_canvas)
        self.canvas.bind_all("<MouseWheel>", self._on_wheel, add="+")
        self.canvas.bind_all("<Prior>", lambda _e: self._scroll_pages(-1), add="+")
        self.canvas.bind_all("<Next>", lambda _e: self._scroll_pages(1), add="+")

        # ---- 状态栏 ----
        bottom = tk.Frame(self.root, bg=THEME["chrome"], height=38)
        bottom.pack(fill="x", side="bottom")
        bottom.pack_propagate(False)
        self.status_left = tk.Label(bottom, text="", bg=THEME["chrome"], fg=THEME["dim"],
                                    font=(self.mono, F_SMALL), anchor="w")
        self.status_left.pack(side="left", padx=(16, 12))
        self.status_mid = tk.Label(bottom, text="", bg=THEME["chrome"], fg=THEME["dim"],
                                   font=(self.ui, F_SMALL), anchor="center")
        self.status_mid.pack(side="left", fill="x", expand=True)
        self.status_right = tk.Label(bottom, text="", bg=THEME["chrome"], fg=THEME["dim"],
                                     font=(self.mono, F_SMALL), anchor="e")
        self.status_right.pack(side="right", padx=(12, 16))
        self._clock_id = None
        self._tick()

    def _on_inner(self, _e=None):
        self.canvas.configure(scrollregion=self.canvas.bbox("all"))

    def _on_canvas(self, event):
        width = min(max(event.width - 20, 420), 1400)
        x = max(0, (event.width - width) // 2)
        self.canvas.coords(self.window, x, 0)
        self.canvas.itemconfigure(self.window, width=width)

    def _on_wheel(self, event):
        try:
            self.canvas.yview_scroll(int(-1 * (event.delta / 120)), "units")
        except Exception:
            pass

    def _scroll_pages(self, direction):
        try:
            self.canvas.yview_scroll(direction * 4, "units")
        except Exception:
            pass

    def _tick(self):
        try:
            self.status_right.configure(text=time.strftime("%Y-%m-%d %H:%M:%S"))
            self._clock_id = self.root.after(1000, self._tick)
        except Exception:
            pass

    # -- 地址栏 ---------------------------------------------------------- #
    def _addr_for(self, route):
        return wangzhi.address(self.base, route)

    def _on_address(self):
        raw = self.addr_var.get().strip()
        if not raw:
            return
        route = wangzhi.parse_address(raw)
        if not route:
            self.set_status("请在地址栏输入 %s/路由" % self.base)
            return
        if self.routes and route not in self.routes:
            self.set_status("没有这个页面：%s" % route)
            return
        self.goto(route)

    # -- 导航 ------------------------------------------------------------ #
    def goto(self, route, push=True):
        if self.routes and route not in self.routes:
            self.set_status("没有这个页面：%s" % route)
            return
        if push:
            self.history = self.history[: self.index + 1]
            self.history.append(route)
            self.index = len(self.history) - 1
        self.route = route
        self.fields = {}
        self.addr_var.set(self._addr_for(route))
        self._load()

    def back(self):
        if self.index > 0:
            self.index -= 1
            self.route = self.history[self.index]
            self.fields = {}
            self.addr_var.set(self._addr_for(self.route))
            self._load()

    def forward(self):
        if self.index < len(self.history) - 1:
            self.index += 1
            self.route = self.history[self.index]
            self.fields = {}
            self.addr_var.set(self._addr_for(self.route))
            self._load()

    def reload(self):
        if self.route:
            self._load()

    # -- 加载 ------------------------------------------------------------ #
    def _load(self, action=None, fields=None, arg=None):
        route = self.route or START_ROUTE
        t0 = time.perf_counter()
        # 用网址取页面：GET/POST 到 http://127.0.0.1:端口/api/render
        resp = wangzhi.render(self.base, route, action=action, fields=fields or {},
                              arg=arg, token=self.token)
        self._draw(resp, (time.perf_counter() - t0) * 1000)
        # 登录成功后自动进首页（页面本身只负责给令牌）
        if (self.auto_home and action == "denglu" and self.token
                and route == "denglu" and resp.get("zhuangtai") == 200):
            self.goto("shouye")

    def _draw(self, resp, elapsed=0.0):
        self.last = resp
        new_token = resp.get("lingpai")
        # 只有页面明确给出非空令牌才更换会话；空串表示"不改变"
        if isinstance(new_token, str) and new_token:
            self.token = new_token
        for child in self.inner.winfo_children():
            child.destroy()
        doc = resp.get("shu") or {"type": "ye", "children": []}
        try:
            Renderer(self, self.inner, doc, self.fields)
        except Exception as exc:                       # noqa: BLE001
            tk.Label(self.inner, text="页面绘制失败：%s" % exc, bg=THEME["bg"],
                     fg=TONE["bad"], font=(self.ui, F_TEXT)).pack(pady=20)
        self.canvas.yview_moveto(0)
        self._rebuild_header()
        title = resp.get("biaoti") or ROUTE_TITLES.get(self.route, self.route or "")
        self.root.title("%s · %s" % (SYSTEM_TITLE, title))
        self.status_left.configure(text=self._addr_for(self.route or START_ROUTE))
        ident = resp.get("identity") or "游客"
        self.status_mid.configure(text="%s · 就绪 · %d 个节点 · %.0f 毫秒"
                                  % (ident, resp.get("jiedian", 0), elapsed))
        for msg in resp.get("rizhi") or []:
            self.log(str(msg))
        self.canvas.update_idletasks()
        self.canvas.configure(scrollregion=self.canvas.bbox("all"))

    def _rebuild_header(self):
        for child in self.nav_frame.winfo_children():
            child.destroy()
        for child in self.account.winfo_children():
            child.destroy()
        info = wangzhi.nav(self.base, self.token)
        items = [tuple(x) for x in (info.get("nav") or [])]
        if not items:
            items = [("denglu", "登录"), ("zhuce", "注册")]
        # 菜单多时折成两行（教师 19 项、管理员 22 项），避免被窗口右边缘裁掉
        per_row = 14 if len(items) > 14 else len(items)
        rows = [items[i:i + per_row] for i in range(0, len(items), max(1, per_row))]
        for row_items in rows:
            row = tk.Frame(self.nav_frame, bg=THEME["header"])
            row.pack(fill="x", pady=(0, 2))
            for route, label in row_items:
                active = route == self.route
                btn = tk.Button(
                    row, text=label, bd=0, relief="flat",
                    bg=THEME["accent_soft"] if active else THEME["header"],
                    fg=THEME["accent"] if active else THEME["ink"],
                    activebackground=THEME["accent_soft"], activeforeground=THEME["accent"],
                    font=(self.ui, F_NAV, "bold" if active else "normal"),
                    padx=18, pady=11, cursor="hand2",
                    command=lambda r=route: self.goto(r))
                btn.pack(side="left", padx=(0, 3))
        ident = info.get("identity") or "游客"
        tk.Label(self.account, text=ident, bg=THEME["header"],
                 fg=THEME["ink"] if self.token else THEME["dim"],
                 font=(self.ui, F_NAV, "bold")).pack(side="left", padx=(0, 18))
        if self.token:
            tk.Button(self.account, text="退出", bd=0, relief="flat",
                      bg=THEME["panel2"], fg=THEME["dim"],
                      activebackground=THEME["sel"], activeforeground=THEME["ink"],
                      font=(self.ui, F_SMALL), padx=16, pady=9, cursor="hand2",
                      command=self.logout).pack(side="left")

    # -- 动作 ------------------------------------------------------------ #
    def on_action(self, action, fields, args):
        self.log("动作 %s" % action)
        self._load(action=action, fields=fields, arg=args)

    def on_enter(self):
        """在任意输入框按回车：触发当前页面的主按钮（动作名 primary 找不到就用登录/查询）。"""
        doc_actions = self.primary_actions()
        if not doc_actions:
            return
        action, args = doc_actions[0]
        fields = {name: var.get() for name, var in self.fields.items()}
        self.on_action(action, fields, args)

    def primary_actions(self):
        out = []
        doc = (self.last or {}).get("shu") or {}

        def walk(node):
            if not isinstance(node, dict):
                return
            if node.get("type") == "anniu" and node.get("dongzuo"):
                out.append((node["dongzuo"], node.get("canshu")))
            for child in node.get("children") or []:
                walk(child)

        walk(doc)
        return out

    def logout(self):
        self.token = ""
        self.goto("denglu")
        self.on_action("tuichu", {}, None)

    # -- 自动化接口（截图脚本用） ---------------------------------------- #
    def fill(self, values):
        for name, value in (values or {}).items():
            var = self.fields.get(name)
            if var is None:
                var = tk.StringVar()
                self.fields[name] = var
            var.set("" if value is None else str(value))
        self.root.update_idletasks()
        self.root.update()

    def act(self, action, args=None):
        fields = {name: var.get() for name, var in self.fields.items()}
        self.on_action(action, fields, args)
        self.settle()

    def shot(self, path):
        from paizhao import paizhao

        self.settle(240)
        if self._clock_id is not None:
            try:
                self.root.after_cancel(self._clock_id)
            except Exception:
                pass
            self._clock_id = None
        try:
            return paizhao(self.root, path)
        finally:
            try:
                self._clock_id = self.root.after(1000, self._tick)
            except Exception:
                self._clock_id = None

    def settle(self, ms=260):
        deadline = time.time() + ms / 1000.0
        while time.time() < deadline:
            try:
                self.root.update()
            except Exception:
                return
            time.sleep(0.01)
        try:
            self.root.update_idletasks()
            self.root.update()
        except Exception:
            pass

    def text_now(self):
        out = []

        def walk(widget):
            try:
                text = widget.cget("text")
                if text:
                    out.append(str(text))
            except Exception:
                pass
            for child in widget.winfo_children():
                walk(child)

        for child in self.inner.winfo_children():
            walk(child)
        return "\n".join(out)

    def wrap_px(self):
        try:
            width = self.canvas.winfo_width()
        except Exception:
            width = 1000
        if width < 200:
            width = 1000
        return max(420, min(width - 90, 1240))

    def set_status(self, message):
        self.status_mid.configure(text=message)
        self.log(message)

    def log(self, message):
        self.logs.append({"t": time.strftime("%H:%M:%S"), "text": str(message)})

    def run(self):
        self.root.mainloop()

    def destroy(self):
        try:
            self.root.destroy()
        except Exception:
            pass


def main(argv=None):
    import argparse

    _load_service_info()
    ap = argparse.ArgumentParser(description="TRAIT 专用浏览器")
    ap.add_argument("route", nargs="?", default=None,
                    help="初始页面（路由名）；可用：" + ", ".join(ROUTES or ["（连上服务后可知）"]))
    ap.add_argument("--geometry", default=None)
    ap.add_argument("--shot", default=None, help="加载后截图到指定路径并退出")
    ap.add_argument("--token", default="")
    args = ap.parse_args(argv)
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    app = Browser(route=args.route, geometry=args.geometry)
    if args.token:
        app.token = args.token
        app.reload()
    if args.shot:
        app.settle(400)
        size = app.shot(args.shot)
        print("wrote %s -> %s" % (os.path.normpath(args.shot), size))
        app.destroy()
        return 0
    app.run()
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
