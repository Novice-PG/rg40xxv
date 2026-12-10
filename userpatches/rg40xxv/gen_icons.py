#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""A42: rg40xxv 桌面图标统一生成器 — 去白边重生成 + 程序化补画新图

A30 白边根因 (2026-10-04 像素取证):
  素材 = 豆包彩色卡片漂在纯白 1536² 画布上 (terminal 例外是满幅渐变),
  A30 直接对整张白底图做圆角遮罩 → 白底圈成为图标贴边
  (editor 20px / files 31px / rgb 14px / wallpaper 13px @128, 近白 100%)。
  第二重来源: LANCZOS 缩放时外部白底 RGB 混进边缘 alpha 带。

统一管线 process(im):
  1. S = max(R,G,B)-min(R,G,B) 灰度图 (白底/灰投影 S≈0, 彩色卡片 S 大)
  2. 仅当种子(四角)低饱和 (S<=LOW_S) 才 flood 外部低饱和区;
     标记用 flood 前后 diff (防原图 S 恰等于标记值误判 — terminal 实测教训)
  3. ext→alpha=0, ext 区 RGB 涂黑 (防 LANCZOS 混白)
  4. 白底素材 (透明占比>10%): 按 alpha bbox 裁出卡片 → 拉伸满幅正方形
     (卡片近正方, 形变<3%; 满幅统一各图标视觉大小)
  5. r=11% 圆角遮罩 (4x 超采样 → LANCZOS 抗锯齿)
  6. LANCZOS 出 48/64/128 三档

draw_*: 程序化画 5 张新图 (A42 补图标: 亮度/连接状态/电源/图片查看器/应用列表)
  底 = 对角蓝→紫渐变 (与 A30 素材卡片同色系), 图形 = 纯白符号,
  4x 超采样抗锯齿, 之后走同一 process 管线。

用法 (权威位置 userpatches/rg40xxv/gen_icons.py, 素材 icons-src/, 输出 icons/):
  python3 gen_icons.py            # 全部: 5 重生成 + 5 新画
  python3 gen_icons.py files ...  # 只处理指定名
"""
import math
import os
import sys

from PIL import Image, ImageChops, ImageDraw

SRC = os.path.dirname(os.path.abspath(__file__))
# 素材查找: ① 脚本旁 icons-src/ (git 权威布局) ② 脚本同目录 (原素材位置兼容)
ASSET_DIRS = (os.path.join(SRC, "icons-src"), SRC)
# 输出=权威成品目录 (build 安装循环直接读 icons/, 就地生成无需 cp)
OUT = os.path.join(SRC, "icons")

# ---- 老 5 图: 图↔素材定案 (B11) ----
MAP = {
    "terminal": "应用图标设计方案.png",
    "rgb": "应用图标设计方案(1).png",
    "files": "应用图标设计方案(2).png",
    "editor": "应用图标设计方案(3).png",
    "wallpaper": "应用图标设计方案(5).png",
}
# ---- 新 5 图: 程序化绘制 (A42 补图标) ----
DRAWN = ("brightness", "netinfo", "power", "gpicview", "apps")

SIZES = (48, 64, 128)
CANVAS = 512           # 统一中间画布
SS = 4                 # 形状超采样倍数
R_RATIO = 0.11         # 圆角半径 = 画布 11% (与 A30 遮罩同款)
SAT_THRESH = 20        # flood 容忍饱和度 (白底种子 S≈0)
LOW_S = 25             # 种子饱和度上限: 超过=彩色满幅素材, 不抠
WHITE_BG_RATIO = 0.10  # 透明占比超过它 = 白底素材, 需裁切满幅

# 渐变两端 (取 A30 素材卡片色系: 蓝 → 紫)
GRAD_A = (66, 110, 215)
GRAD_B = (168, 72, 205)


def _asset(name):
    """素材路径: icons-src/ 优先, 同目录兜底。"""
    for base in ASSET_DIRS:
        p = os.path.join(base, name)
        if os.path.exists(p):
            return p
    raise SystemExit("素材缺失: %s (查找过: %s)" % (name, ASSET_DIRS))


# ================= 统一管线 =================
def sat_skeleton(im):
    """S = max-min 通道差灰度图。"""
    r, g, b = im.convert("RGB").split()
    mx = ImageChops.lighter(ImageChops.lighter(r, g), b)
    mn = ImageChops.darker(ImageChops.darker(r, g), b)
    return ImageChops.subtract(mx, mn)


def cutout(im):
    """白底卡片抠图 → RGBA (外部透明+涂黑)。满幅彩色素材原样返回。"""
    im = im.convert("RGB")
    S = sat_skeleton(im)
    w, h = S.size
    seeds = ((0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1))
    low = [s for s in seeds if S.getpixel(s) <= LOW_S]
    alpha = Image.new("L", (w, h), 255)
    if low:
        # diff 标记: flood 前后变化的像素 = 外部区 (原 S 恰==标记值也不误判)
        before = S.copy()
        for s in low:
            ImageDraw.floodfill(S, s, 128, thresh=SAT_THRESH)
        ext = ImageChops.difference(S, before).point(
            lambda v: 255 if v else 0)
        alpha = ImageChops.invert(ext)   # 外部=0
        # mask=255 处取 image1: alpha 内部=255→原图, 外部=0→black
        # (A42 实测教训: 这里曾接反成 invert(alpha), 内部全被涂黑显示黑块)
        black = Image.new("RGB", im.size, (0, 0, 0))
        im = Image.composite(im, black, alpha)
    out = im.convert("RGBA")
    out.putalpha(alpha)
    return out


def rounded_mask(size, r_ratio=R_RATIO):
    """4x 超采样抗锯齿圆角遮罩 (L)。"""
    ss = SS
    m = Image.new("L", (size * ss, size * ss), 0)
    d = ImageDraw.Draw(m)
    r = int(size * ss * r_ratio)
    d.rounded_rectangle([0, 0, size * ss - 1, size * ss - 1],
                        radius=r, fill=255)
    return m.resize((size, size), Image.LANCZOS)


def process(im, name, src_label):
    """统一管线: cutout → (白底裁满幅) → 圆角遮罩 → 三档输出 + 诊断。"""
    card = cutout(im)
    w, h = card.size
    ext_pct = card.split()[3].histogram()[0] / float(w * h)
    if ext_pct > WHITE_BG_RATIO:
        # 白底素材: 裁出卡片本体 → 拉伸满幅 (统一视觉大小)
        bb = card.split()[3].getbbox()
        card = card.crop(bb)
    # 统一缩到画布
    card = card.resize((CANVAS, CANVAS), Image.LANCZOS)
    # 圆角遮罩 (乘到已有 alpha 上)
    a = ImageChops.multiply(card.split()[3], rounded_mask(CANVAS))
    card.putalpha(a)

    # 三档输出
    for s in SIZES:
        card.resize((s, s), Image.LANCZOS).save(
            os.path.join(OUT, "rg40xxv-%s-%d.png" % (name, s)))

    # ---- 诊断 @128 ---- (先持有 resize 结果再 load, 防临时对象被 GC 悬空)
    small = card.resize((128, 128), Image.LANCZOS)
    px = small.load()
    xs = [x for x in range(128) for y in range(128) if px[x, y][3] > 50]
    ys = [y for x in range(128) for y in range(128) if px[x, y][3] > 50]
    x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
    edge = []
    for x in range(128):
        for y in range(1, 127):
            p = px[x, y]
            if p[3] > 200 and (px[x, y - 1][3] < 50 or px[x, y + 1][3] < 50):
                edge.append(p[:3])
    for y in range(128):
        for x in range(1, 127):
            p = px[x, y]
            if p[3] > 200 and (px[x - 1, y][3] < 50 or px[x + 1, y][3] < 50):
                edge.append(p[:3])
    white = sum(1 for p in edge if min(p) > 235)
    m = 4
    holes = sum(1 for x in range(x0 + m, x1 - m)
                for y in range(y0 + m, y1 - m) if px[x, y][3] < 50)
    # 黑像素占比: alpha>0 但 RGB 近全黑 (涂黑 bug 检出, 应≈0%)
    blk = blk_n = 0
    for x in range(128):
        for y in range(128):
            p = px[x, y]
            if p[3] > 50:
                blk_n += 1
                if max(p[:3]) < 8:
                    blk += 1
    print("%-10s [%s] 透明=%.1f%% bbox=(%d,%d)-(%d,%d) "
          "边界环白=%d/%d 内部穿孔=%d 黑像素=%.1f%%"
          % (name, src_label, ext_pct * 100, x0, y0, x1, y1,
             white, len(edge), holes, 100.0 * blk / max(blk_n, 1)))


# ================= 程序化绘制 (新 5 图) =================
def _grad(size):
    """对角蓝→紫渐变底 (小图插值放大, 免逐像素)。"""
    n = 128
    im = Image.new("RGB", (n, n))
    px = im.load()
    for y in range(n):
        for x in range(n):
            t = (x + y) / float(2 * (n - 1))
            px[x, y] = tuple(int(GRAD_A[i] + (GRAD_B[i] - GRAD_A[i]) * t)
                             for i in range(3))
    return im.resize((size, size), Image.LANCZOS)


def _compose(size, draw_fn):
    """渐变底 + 4x 超采样白色符号 → RGBA 满幅素材。"""
    base = _grad(size)
    big = size * SS
    layer = Image.new("L", (big, big), 0)
    d = ImageDraw.Draw(layer)
    draw_fn(d, big)
    layer = layer.resize((size, size), Image.LANCZOS)
    white = Image.new("RGB", (size, size), (255, 255, 255))
    out = base.convert("RGBA")
    out.paste(white, (0, 0), layer)
    return out


def draw_brightness(d, S):
    """亮度: 太阳 (圆 + 8 条圆头射线)。"""
    c = S // 2
    r = int(S * 0.115)
    d.ellipse([c - r, c - r, c + r, c + r], fill=255)
    lw = int(S * 0.052)
    r0, r1 = int(S * 0.185), int(S * 0.30)
    for k in range(8):
        ang = math.radians(k * 45)
        x0, y0 = c + r0 * math.cos(ang), c + r0 * math.sin(ang)
        x1, y1 = c + r1 * math.cos(ang), c + r1 * math.sin(ang)
        d.line([x0, y0, x1, y1], fill=255, width=lw)
        # 圆头
        for (x, y) in ((x0, y0), (x1, y1)):
            d.ellipse([x - lw // 2, y - lw // 2,
                       x + lw // 2, y + lw // 2], fill=255)


def draw_netinfo(d, S):
    """连接状态: WiFi (3 层上弧 + 圆点)。"""
    c = S // 2
    lw = int(S * 0.055)
    cy = int(S * 0.66)          # 点的位置偏下, 弧心也在点上
    for rr in (0.20, 0.31, 0.42):
        r = int(S * rr)
        d.arc([c - r, cy - r, c + r, cy + r], start=180, end=360,
              fill=255, width=lw)
    pr = int(S * 0.058)
    d.ellipse([c - pr, cy - pr, c + pr, cy + pr], fill=255)


def draw_power(d, S):
    """电源: 经典电源符号 (270° 环 + 竖线)。"""
    c = S // 2
    lw = int(S * 0.075)
    r = int(S * 0.27)
    d.arc([c - r, c - r, c + r, c + r], start=-45, end=225,
          fill=255, width=lw)
    x = c
    y0 = int(S * 0.20)
    y1 = int(S * 0.47)
    d.line([x, y0, x, y1], fill=255, width=lw)
    d.ellipse([x - lw // 2, y0 - lw // 2, x + lw // 2, y0 + lw // 2],
              fill=255)


def draw_gpicview(d, S):
    """图片查看器: 相框 (圆角描边) + 山峰 + 太阳。"""
    lw = int(S * 0.042)
    x0, y0 = int(S * 0.17), int(S * 0.235)
    x1, y1 = int(S * 0.83), int(S * 0.765)
    d.rounded_rectangle([x0, y0, x1, y1], radius=int(S * 0.05),
                        outline=255, width=lw)
    # 太阳 (右上)
    sr = int(S * 0.055)
    sx, sy = int(S * 0.68), int(S * 0.375)
    d.ellipse([sx - sr, sy - sr, sx + sr, sy + sr], fill=255)
    # 山峰 (底边之上)
    base_y = y1 - lw - int(S * 0.03)
    d.polygon([(int(S * 0.24), base_y),
               (int(S * 0.45), int(S * 0.44)),
               (int(S * 0.66), base_y)], fill=255)
    d.polygon([(int(S * 0.55), base_y),
               (int(S * 0.70), int(S * 0.52)),
               (int(S * 0.80), base_y)], fill=255)


def draw_apps(d, S):
    """应用列表: 3×3 圆角方块。"""
    n, gap = 3, int(S * 0.055)
    cell = int((S * 0.66 - gap * 2) / n)
    start = (S - (cell * n + gap * (n - 1))) // 2
    rad = int(cell * 0.16)
    for i in range(n):
        for j in range(n):
            x = start + i * (cell + gap)
            y = start + j * (cell + gap)
            d.rounded_rectangle([x, y, x + cell, y + cell],
                                radius=rad, fill=255)


DRAW_FN = {
    "brightness": draw_brightness,
    "netinfo": draw_netinfo,
    "power": draw_power,
    "gpicview": draw_gpicview,
    "apps": draw_apps,
}


# ================= main =================
def main():
    names = sys.argv[1:]
    os.makedirs(OUT, exist_ok=True)

    todo_files = [n for n in (names or MAP) if n in MAP]
    todo_drawn = [n for n in (names or DRAWN) if n in DRAWN]
    if names and not (todo_files or todo_drawn):
        sys.exit("未知图标名: %s" % names)

    for n in todo_files:
        process(Image.open(_asset(MAP[n])), n, "素材")
    for n in todo_drawn:
        process(_compose(CANVAS, DRAW_FN[n]), n, "绘制")


if __name__ == "__main__":
    main()
