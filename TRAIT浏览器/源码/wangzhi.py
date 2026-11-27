#!/usr/bin/env python3
"""wangzhi.py — 专用浏览器 · 网址客户端。

浏览器**不读本地文件**，一切通过网址取：

    http://127.0.0.1:7080/denglu      页面（HTML）
    POST /api/render                  取文档树（浏览器自己画）
    GET  /api/nav?token=…             取导航栏
    GET  /api/health                  取系统名、路由表

这个文件只做三件事：
  1. 探测服务在不在线；
  2. 用标准库 urllib 发请求、收 JSON；
  3. 把异常统一变成 {"zhuangtai": 500, …}，让界面显示错误页而不是崩掉。

**不包含任何业务语义**：路由表、系统名都从 /api/health 取，
页面内容由服务端算，浏览器只负责画。
"""
from __future__ import annotations

import json
import os
import socket
import time
import urllib.error
import urllib.request

HOST = "127.0.0.1"
DEFAULT_PORT = int(os.environ.get("GONGDU_PORT", "7080"))


def base_of(port=DEFAULT_PORT, host=HOST):
    return "http://%s:%d" % (host, port)


def port_open(port=DEFAULT_PORT, host=HOST, timeout=0.4):
    try:
        with socket.create_connection((host, port), timeout=timeout):
            return True
    except OSError:
        return False


def health(base, timeout=3):
    """取 /api/health；失败返回 None。"""
    try:
        with urllib.request.urlopen(base + "/api/health", timeout=timeout) as resp:
            return json.loads(resp.read().decode("utf-8"))
    except Exception:                                  # noqa: BLE001
        return None


def wait_service(base, seconds=6.0):
    """等服务起来（最多等 seconds 秒）。"""
    end = time.time() + seconds
    while time.time() < end:
        if health(base):
            return True
        time.sleep(0.1)
    return False


def find_service(start_port=DEFAULT_PORT, span=20):
    """从 start_port 起找第一个在线且有 /api/health 的端口，返回 (base, health)。"""
    for port in range(start_port, start_port + span):
        base = base_of(port)
        if not port_open(port):
            continue
        info = health(base)
        if info:
            return base, info
    return None, None


def _post(base, path, payload, timeout=25):
    data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
    req = urllib.request.Request(
        base + path, data=data,
        headers={"Content-Type": "application/json; charset=utf-8"})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return json.loads(resp.read().decode("utf-8"))


def _get(base, path, timeout=10):
    with urllib.request.urlopen(base + path, timeout=timeout) as resp:
        return json.loads(resp.read().decode("utf-8"))


def _fail(base, message):
    return {"zhuangtai": 500, "ok": False, "cuo": "FEIWU",
            "tishi": message, "biaoti": "访问失败",
            "shu": {"type": "ye", "children": [
                {"type": "ti", "ji": 1, "wenzi": "访问失败"},
                {"type": "duan", "wenzi": message, "se": "bad"},
                {"type": "duan", "wenzi": "当前网址：%s" % base},
                {"type": "duan",
                 "wenzi": "请先启动本地网址服务，然后刷新本页。"},
            ]}}


def render(base, route, action=None, fields=None, arg=None, token="", timeout=25):
    """取一页的文档树。action 非空时提交表单。"""
    payload = {"route": route, "action": action or "",
               "fields": fields or {}, "arg": arg, "token": token or ""}
    try:
        return _post(base, "/api/render", payload, timeout=timeout)
    except urllib.error.HTTPError as exc:
        return _fail(base, "服务返回 %s" % exc.code)
    except Exception as exc:                           # noqa: BLE001
        return _fail(base, "连不上服务：%s" % exc)


def nav(base, token=""):
    try:
        info = _get(base, "/api/nav?token=%s" % (token or ""))
        return {"nav": info.get("nav") or [], "identity": info.get("identity") or "游客"}
    except Exception:                                  # noqa: BLE001
        return {"nav": [], "identity": "游客"}


def address(base, route):
    return "%s/%s" % (base.rstrip("/"), route)


def parse_address(raw):
    """把用户敲进地址栏的东西变成路由：支持完整网址、/路由、裸路由。"""
    text = (raw or "").strip()
    if not text:
        return ""
    if "://" in text:
        text = text.split("://", 1)[1]
        if "/" in text:
            text = text.split("/", 1)[1]
        else:
            text = ""
    text = text.split("?", 1)[0].split("#", 1)[0]
    text = text.strip("/")
    if "/" in text:
        text = text.rsplit("/", 1)[-1]
    return text
