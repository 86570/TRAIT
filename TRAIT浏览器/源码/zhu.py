#!/usr/bin/env python3
"""专用浏览器 · 启动入口。

用法：
    trait_browser.exe                   打开浏览器（自动找本地服务）
    trait_browser.exe ziku              直接进某个页面
    trait_browser.exe --port 7080       指定服务端口
    trait_browser.exe --url             只打印要访问的网址
    trait_browser.exe --shot a.png      打开后截图再退出（自动化用）

浏览器只做一件事：**用网址访问本地服务，把返回的文档树画成界面**。
它不知道任何业务字段，系统名、路由表、起始页都从 /api/health 取。
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    import wangzhi
    import chuang

    # --port 提前处理：决定去哪找服务
    if "--port" in argv:
        idx = argv.index("--port")
        if idx + 1 < len(argv):
            wangzhi.DEFAULT_PORT = int(argv[idx + 1])
        del argv[idx:idx + 2]

    if "--url" in argv:
        argv.remove("--url")
        base, _info = wangzhi.find_service()
        route = [a for a in argv if not a.startswith("-")]
        route = route[0] if route else "denglu"
        print(wangzhi.address(base or wangzhi.base_of(), route))
        return 0

    return chuang.main(argv)


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
