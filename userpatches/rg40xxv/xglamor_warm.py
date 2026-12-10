#!/usr/bin/env python3
"""xglamor-warm — X/GL 栈页缓存预热（重放 Xorg 的 dlopen 读集）。

背景：glamor 洞 3.3s 实为冷启动 SD 读——eglInitialize 走
libEGL_mesa → libdril → libgallium，而 libgallium 无条件
NEEDED libLLVM.so.19.1(123MB)+libz3(27MB)，Xorg 首启 read_bytes≈78MB。
本脚本在 systemd 早窗（root 就绪后、getty/startx 之前）后台
用 CDLL 重放同一条加载链：dlopen 的页触达模式与 Xorg 逐字节一致
（ELF 头/重定位表），页缓存随后常驻，Xorg 真启动时全命中。
进程退出即卸载映射，但页缓存保留——零运行期风险。

字节集构成：
  1. libgallium-*.so 全局 glob → 自动拉 LLVM/z3/epoxy 等 NEEDED 链
  2. /usr/lib/xorg/modules/**/*.so 全 glob（glamoregl/glx/modesetting…）
  3. dri/libdril_dri.so + libEGL_mesa（显式兜底）
  4. Xorg/i3/pcmanfm/picom/xrdb 的 ldd 运行时集（小，盖住登录链）
任何单库加载失败只记 stderr 不中断（热身失败=维持现状，不更坏）。
"""
import ctypes
import glob
import os
import subprocess
import sys
import time

DRI = "/usr/lib/aarch64-linux-gnu/dri"
XMOD = "/usr/lib/xorg/modules"
BIN = ["usr/lib/xorg/Xorg", "usr/bin/i3", "usr/bin/pcmanfm",
       "usr/bin/picom", "usr/bin/xrdb"]

t0 = time.monotonic()  # A59观察项: 开机墙钟会跳变, 绝对epoch计时被污染(6083s假值)
libs = []
libs += sorted(glob.glob("/usr/lib/aarch64-linux-gnu/libgallium-*.so*"))
libs += sorted(glob.glob(XMOD + "/**/*.so", recursive=True))
libs += sorted(glob.glob(DRI + "/libdril_dri.so"))
libs += sorted(glob.glob("/usr/lib/aarch64-linux-gnu/libEGL_mesa.so*"))
for b in BIN:
    p = "/" + b
    if not os.path.exists(p):
        continue
    try:
        out = subprocess.run(["ldd", p], capture_output=True, text=True,
                             timeout=20).stdout
    except Exception as e:
        sys.stderr.write("ldd %s: %s\n" % (p, e))
        continue
    for line in out.splitlines():
        if "=>" in line:
            parts = line.split("=>")
            if len(parts) > 1:
                tgt = parts[1].strip().split()[0]
                if tgt.startswith("/"):
                    libs.append(tgt)

# 去重保序
seen, uniq = set(), []
for l in libs:
    if l not in seen and os.path.exists(l):
        seen.add(l)
        uniq.append(l)

ok = fail = 0
for l in uniq:
    try:
        ctypes.CDLL(l)
        ok += 1
    except OSError as e:
        fail += 1
        sys.stderr.write("skip %s: %s\n" % (l, e))

sys.stderr.write("xglamor-warm: %d loaded, %d failed, %.2fs\n"
                 % (ok, fail, time.monotonic() - t0))
