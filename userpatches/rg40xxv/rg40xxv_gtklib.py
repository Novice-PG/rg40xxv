#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""rg40xxv_gtklib — 三件小应用共享的 GTK 骨架 (A45④ 公共模块化)

抽取 rg40xxv-brightness / rg40xxv-netinfo / rg40xxv-power 三件里
逐字同款的部分 (A45 通读盘点):
  - THEMES  昼夜配色 (公共值全集; netinfo 的 day.hilite 特例在 netinfo
    本地覆盖 —— 它的 entry 底色比族款深一档, 保持原视觉不动)
  - read_theme()      读 ~/.config/rg40xxv/theme (缺省/出错 = day)
  - load_css(tpl)     当前 theme 取色 + 格式化 CSS + 装到 screen,
                      返回取色 dict
  - build_css(tpl, provider=None, themes=None)
                      (重新)加载 CSS；传已有 provider 即原地换主题，供常驻
                      窗口跟随昼夜切换 (A125) (界面取当前色用)
  - float_via_i3(t)   350ms 后 i3-msg [title=...] 浮动居中 (i3 不在静默跳过)

装到 /usr/local/bin/rg40xxv_gtklib.py, 三件以同目录 sys.path.insert
方式 import (不依赖 dist-packages 版本路径)。

各件的 CSS 模板/窗口结构/main 单实例样板仍留在各件内 —— 它们各不相同。
"""
import os
import subprocess

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, GLib, Gtk  # noqa: E402

# OSK 同款昼夜配色: bg 米白/墨底, fg 深灰/浅字, hilite 底色微深,
# sub 暗角标, accent 全系统一致 (day #3d6fb4 / night #7fb2e8),
# selfocus 聚焦浅蓝填充 (A43/A44 口径), trough 亮度滑轨。
# 键是"全集": 各件 CSS 用到哪些就取哪些, 多余键对 % 格式化无害。
THEMES = {
    "day": {
        "bg": "#e9e6de", "fg": "#373a40", "sub": "#87847d",
        "hilite": "#e6e2d8", "accent": "#3d6fb4", "border": "#373a40",
        "selfocus": "#c8d9ef", "trough": "#dedad2",
    },
    "night": {
        "bg": "#181a20", "fg": "#ebf0f5", "sub": "#969eaa",
        "hilite": "#28313f", "accent": "#7fb2e8", "border": "#ebf0f5",
        "selfocus": "#33507a", "trough": "#23262e",
    },
}


def read_theme():
    """当前主题名: theme 文件内容 = night 才是 night, 其余/出错 = day。"""
    try:
        with open(os.path.expanduser("~/.config/rg40xxv/theme")) as f:
            if f.read().strip() == "night":
                return "night"
    except OSError:
        pass
    return "day"


def build_css(css_template, provider=None, themes=None):
    """(Re)load a CSS template for the current theme.

    provider=None creates a new provider and installs it on the screen (cold
    start).  Passing an existing provider reloads it in place; that is how a
    RESIDENT window follows a day/night switch.  Adding a second provider at
    the same priority instead would leave the old background/entry colours
    in the cascade, so the window would show new markup on an old background.

    Returns (theme_name, provider).
    """
    name = read_theme()
    t = (themes or THEMES)[name]
    css = provider if provider is not None else Gtk.CssProvider()
    css.load_from_data((css_template % t).encode("utf-8"))
    if provider is None:
        Gtk.StyleContext.add_provider_for_screen(
            Gdk.Screen.get_default(), css,
            Gtk.STYLE_PROVIDER_PRIORITY_APPLICATION,
        )
    return name, css


def load_css(css_template):
    """按当前 theme 把 CSS 模板装到 screen, 返回取色 dict。"""
    name, _css = build_css(css_template)
    return THEMES[name]


def prep_float(win):
    """Make i3 float the window on its FIRST map.

    The original flow let the window map as a tiled container and floated it
    350ms later, so the user saw a full-screen window shrink, and the title
    buttons were destroyed/rebuilt while the geometry changed (stutter).  A
    DIALOG hint is in i3's auto-float set, so there is never a tiled frame.
    Must be called before the window is realised/shown.
    """
    win.set_type_hint(Gdk.WindowTypeHint.DIALOG)
    win.set_position(Gtk.WindowPosition.CENTER)


def float_via_i3(title):
    """让 i3 把本窗口浮动居中 — 不改 i3 config、不 reload (规避已知的
    reload 后 nav 不拉起问题); i3 不在(裸跑)时静默跳过。"""
    def _do():
        try:
            subprocess.run(
                ["i3-msg", '[title="%s"] floating enable, move position center'
                 % title],
                capture_output=True, timeout=3,
            )
        except (OSError, subprocess.TimeoutExpired):
            pass
        return False
    GLib.timeout_add(350, _do)
