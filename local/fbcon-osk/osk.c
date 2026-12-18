/*
 * rg40xxv-osk-fb - English on-screen keyboard for the RG40XX V fbcon.
 *
 * Draws on /dev/fb0, reads the H700 gamepad (and volume keys), and injects
 * key events through /dev/uinput.  It is independent of X11/Wayland and
 * needs no Python or external libraries.
 *
 * Controls:
 *   D-pad / left stick: default D-pad moves the key selection one key at a
 *                    time and the left stick sends Up/Down/Left/Right arrow
 *                    keys (history/line editing, works while hidden).
 *                    Press L3 (stick click) to swap the two roles at runtime:
 *                    D-pad becomes arrow keys and stick moves the selection.
 *   Menu             show/hide keyboard
 *   A (BTN_EAST)     type selected key
 *   B (BTN_SOUTH)    Backspace
 *   X (BTN_WEST)     Tab
 *   Y (BTN_NORTH)    Space
 *   Start            Enter
 *   Select           sticky Ctrl (one-shot)
 *   L1               Shift (double tap = Caps lock)
 *   R1               SYM layer toggle
 *   L2               Esc
 *   R2               Delete (forward delete)
 *   Volume+ / Volume- keep their normal volume role (adjust ALSA mixer)
 *   Menu             show/hide keyboard
 *
 * The whole OSK can be turned off as a service:
 *   systemctl disable --now rg40xxv-osk   (or: rg40xxv-osk-ctl off)
 * When the service is not running it holds no device grab, so every gamepad
 * and volume button returns to its stock kernel/console behaviour.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/uinput.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "font8x8.h"

#define FB_DEV   "/dev/fb0"
#define UINPUT_DEV "/dev/uinput"
#define TTY_DEV  "/dev/tty1"
#define GAMEPAD_DEV "/dev/input/event4"
#define VOLUME_DEV  "/dev/input/event2"

/* H700 gamepad codes (physical labels per the board's evdev report) */
#define PAD_A      305 /* BTN_EAST  = printed A */
#define PAD_B      304 /* BTN_SOUTH = printed B */
#define PAD_X      308 /* BTN_WEST  = printed X */
#define PAD_Y      307 /* BTN_NORTH = printed Y */
#define PAD_L1     310
#define PAD_R1     311
#define PAD_L2     312
#define PAD_R2     313
#define PAD_SELECT 314
#define PAD_START  315
#define PAD_MENU   316
#define PAD_L3     317
#define PAD_R3     318
#define PAD_DPAD_UP    544
#define PAD_DPAD_DOWN  545
#define PAD_DPAD_LEFT  546
#define PAD_DPAD_RIGHT 547

#define KB_Y        288   /* bottom 192px: 12 console rows of 16px */
#define KB_H        192
#define KB_ROWS     18    /* console rows left visible above the keyboard */
#define STATUS_H    24
#define ROW_H       32
#define KEY_HEIGHT  30
#define MARGIN      4
#define GAP         2
#define MAX_KEYS    24
#define MAX_ROWS    6

#define REPEAT_DELAY_MS 350
#define REPEAT_RATE_MS  130
#define STICK_DELAY_MS  450
#define STICK_RATE_MS   180
#define DOUBLE_TAP_MS   400
#define NSTICK          4

enum action {
    ACT_CHAR = 0,
    ACT_ESC,
    ACT_BACKSPACE,
    ACT_TAB,
    ACT_ENTER,
    ACT_SPACE,
    ACT_SHIFT,
    ACT_CAPS,
    ACT_CTRL,
    ACT_SYM,
};

struct key {
    const char *label;
    const char *shift_label; /* NULL for special keys */
    int code;                /* linux keycode for character keys */
    enum action action;
    double weight;
};

struct key_rect {
    int x, y, w, h;
};

struct layout {
    int nrows;
    int ncols[MAX_ROWS];
    struct key keys[MAX_ROWS][MAX_KEYS];
    struct key_rect rect[MAX_ROWS][MAX_KEYS];
};

static struct layout L;

/* framebuffer state */
static int fb_fd = -1;
static uint8_t *fb_mem = NULL;
static size_t fb_size = 0;
static struct fb_var_screeninfo vinfo;
static struct fb_fix_screeninfo finfo;
static uint8_t *saved_kb = NULL;
static uint8_t *saved_full_fb = NULL;
static unsigned char *screen_before = NULL;
static unsigned char *screen_compressed = NULL;
static unsigned char *screen_after = NULL;
static bool screen_after_valid = false;
static size_t screen_content_size = 0;
static int screen_cols = 0, screen_rows = 0;
static int orig_cx = 0, orig_cy = 0;
static bool screen_snapshot_valid = false;
static struct winsize orig_winsize;
static bool winsize_saved = false;
static bool resized_on_show = false;
static uint32_t *backbuf = NULL;
static int scr_w = 640, scr_h = 480;

/* uinput state */
static int ui_fd = -1;

/* input + tty */
static int gp_fd = -1, vol_fd = -1, tty_fd = -1, vcsa_fd = -1;
static const char *tty_dev_path = TTY_DEV;
static bool cleared_on_show = false;
static bool compressed_on_show = false;
static bool grabbed = false;
static bool visible = false;
static volatile sig_atomic_t stop_req = 0;
static volatile sig_atomic_t toggle_req = 0;

/* keyboard state */
static int cur_row = 0, cur_col = 0;
static bool shift_one = false;
static bool caps_lock = false;
static bool ctrl_latched = false;
static bool sym_layer = false;
static int64_t last_shift_ms = 0;
static int held_dpad = -1;
static bool control_swapped = false; /* false: D-pad nav / stick arrows */
static int64_t next_repeat_ms = 0;

struct stick_state {
    int code;
    int min, max, center, half;
    int dir;
    int64_t next_repeat_ms;
};
static struct stick_state sticks[NSTICK] = {
    {ABS_X, -32768, 32767, 0, 32767, 0, 0},
    {ABS_Y, -32768, 32767, 0, 32767, 0, 0},
    {ABS_RX, -32768, 32767, 0, 32767, 0, 0},
    {ABS_RY, -32768, 32767, 0, 32767, 0, 0},
};
static void reset_sticks(void)
{
    for (int i = 0; i < NSTICK; i++) {
        sticks[i].dir = 0;
        sticks[i].next_repeat_ms = 0;
    }
}

static int64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static uint32_t pack_color(const struct fb_var_screeninfo *v, uint8_t r, uint8_t g, uint8_t b)
{
    uint32_t out = 0;
    out |= ((uint32_t)(r >> (8 - v->red.length)) & ((1u << v->red.length) - 1)) << v->red.offset;
    out |= ((uint32_t)(g >> (8 - v->green.length)) & ((1u << v->green.length) - 1)) << v->green.offset;
    out |= ((uint32_t)(b >> (8 - v->blue.length)) & ((1u << v->blue.length) - 1)) << v->blue.offset;
    return out;
}

/* colours (RGB) */
enum color_id {
    C_BG, C_KEY, C_KEY_MOD, C_KEY_SEL, C_KEY_SEL_MOD, C_TEXT, C_TEXT_SEL,
    C_STATUS_BG, C_STATUS_TEXT, C_STATUS_ON, C_BORDER
};
static const uint8_t colors[][3] = {
    [C_BG]         = {24, 26, 32},
    [C_KEY]        = {45, 52, 66},
    [C_KEY_MOD]    = {58, 48, 72},
    [C_KEY_SEL]    = {255, 215, 94},
    [C_KEY_SEL_MOD]= {245, 190, 72},
    [C_TEXT]       = {236, 239, 244},
    [C_TEXT_SEL]   = {20, 22, 28},
    [C_STATUS_BG]  = {15, 17, 22},
    [C_STATUS_TEXT]= {180, 188, 200},
    [C_STATUS_ON]  = {255, 215, 94},
    [C_BORDER]     = {88, 98, 118},
};

static uint32_t col(enum color_id c)
{
    return pack_color(&vinfo, colors[c][0], colors[c][1], colors[c][2]);
}

static void buf_fill(uint32_t *buf, int stride_px, int x, int y, int w, int h,
                     int bx, int by, int bw, int bh, uint32_t c)
{
    int x0 = x < bx ? bx : x;
    int y0 = y < by ? by : y;
    int x1 = x + w > bx + bw ? bx + bw : x + w;
    int y1 = y + h > by + bh ? by + bh : y + h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > bw) x1 = bw;
    if (y1 > bh) y1 = bh;
    for (int yy = y0; yy < y1; yy++) {
        uint32_t *p = buf + (size_t)(yy - by) * stride_px + (x0 - bx);
        for (int xx = x0; xx < x1; xx++) *p++ = c;
    }
}

static void buf_text(uint32_t *buf, int stride_px, int bx, int by, int bw, int bh,
                     int x, int y, const char *text, int scale, uint32_t fg)
{
    int xx = x;
    for (const unsigned char *s = (const unsigned char *)text; *s; s++, xx += 8 * scale) {
        const unsigned char *glyph = font8x8[*s < 128 ? *s : '?'];
        for (int gy = 0; gy < 8; gy++) {
            unsigned char bits = glyph[gy];
            for (int gx = 0; gx < 8; gx++) {
                if (!(bits & (0x80 >> gx))) continue;
                int px = xx + gx * scale;
                int py = y + gy * scale;
                if (px < bx || py < by || px + scale > bx + bw || py + scale > by + bh) continue;
                for (int sy = 0; sy < scale; sy++) {
                    uint32_t *p = buf + (size_t)(py + sy - by) * stride_px + (px - bx);
                    for (int sx = 0; sx < scale; sx++) p[sx] = fg;
                }
            }
        }
    }
}

static int text_width(const char *s, int scale)
{
    return (int)strlen(s) * 8 * scale;
}

static bool key_is_modifier(enum action a)
{
    return a == ACT_SHIFT || a == ACT_CAPS || a == ACT_CTRL || a == ACT_SYM ||
           a == ACT_ESC || a == ACT_BACKSPACE || a == ACT_TAB || a == ACT_ENTER;
}

static const char *key_label(const struct key *k, bool *shifted)
{
    bool sh = shift_one || caps_lock || sym_layer;
    if (k->shift_label && sh) {
        if (shifted) *shifted = true;
        return k->shift_label;
    }
    if (shifted) *shifted = false;
    return k->label;
}

static void build_layout(void)
{
    memset(&L, 0, sizeof(L));
    L.nrows = 5;

    /* row 0: Esc 1 2 3 4 5 6 7 8 9 0 - = Bksp */
    struct key r0[] = {
        {"Esc", NULL, KEY_ESC, ACT_ESC, 1.25},
        {"1", "!", KEY_1, ACT_CHAR, 1}, {"2", "@", KEY_2, ACT_CHAR, 1},
        {"3", "#", KEY_3, ACT_CHAR, 1}, {"4", "$", KEY_4, ACT_CHAR, 1},
        {"5", "%", KEY_5, ACT_CHAR, 1}, {"6", "^", KEY_6, ACT_CHAR, 1},
        {"7", "&", KEY_7, ACT_CHAR, 1}, {"8", "*", KEY_8, ACT_CHAR, 1},
        {"9", "(", KEY_9, ACT_CHAR, 1}, {"0", ")", KEY_0, ACT_CHAR, 1},
        {"-", "_", KEY_MINUS, ACT_CHAR, 1}, {"=", "+", KEY_EQUAL, ACT_CHAR, 1},
        {"Bksp", NULL, KEY_BACKSPACE, ACT_BACKSPACE, 2.0},
    };
    /* row 1: Tab q w e r t y u i o p [ ] \ */
    struct key r1[] = {
        {"Tab", NULL, KEY_TAB, ACT_TAB, 1.6},
        {"q", "Q", KEY_Q, ACT_CHAR, 1}, {"w", "W", KEY_W, ACT_CHAR, 1},
        {"e", "E", KEY_E, ACT_CHAR, 1}, {"r", "R", KEY_R, ACT_CHAR, 1},
        {"t", "T", KEY_T, ACT_CHAR, 1}, {"y", "Y", KEY_Y, ACT_CHAR, 1},
        {"u", "U", KEY_U, ACT_CHAR, 1}, {"i", "I", KEY_I, ACT_CHAR, 1},
        {"o", "O", KEY_O, ACT_CHAR, 1}, {"p", "P", KEY_P, ACT_CHAR, 1},
        {"[", "{", KEY_LEFTBRACE, ACT_CHAR, 1}, {"]", "}", KEY_RIGHTBRACE, ACT_CHAR, 1},
        {"\\", "|", KEY_BACKSLASH, ACT_CHAR, 1},
    };
    /* row 2: Caps a s d f g h j k l ; ' Enter */
    struct key r2[] = {
        {"Caps", NULL, KEY_CAPSLOCK, ACT_CAPS, 1.8},
        {"a", "A", KEY_A, ACT_CHAR, 1}, {"s", "S", KEY_S, ACT_CHAR, 1},
        {"d", "D", KEY_D, ACT_CHAR, 1}, {"f", "F", KEY_F, ACT_CHAR, 1},
        {"g", "G", KEY_G, ACT_CHAR, 1}, {"h", "H", KEY_H, ACT_CHAR, 1},
        {"j", "J", KEY_J, ACT_CHAR, 1}, {"k", "K", KEY_K, ACT_CHAR, 1},
        {"l", "L", KEY_L, ACT_CHAR, 1}, {";", ":", KEY_SEMICOLON, ACT_CHAR, 1},
        {"'", "\"", KEY_APOSTROPHE, ACT_CHAR, 1},
        {"Enter", NULL, KEY_ENTER, ACT_ENTER, 2.0},
    };
    /* row 3: Shift z x c v b n m , . / Shift */
    struct key r3[] = {
        {"Shift", NULL, KEY_LEFTSHIFT, ACT_SHIFT, 2.2},
        {"z", "Z", KEY_Z, ACT_CHAR, 1}, {"x", "X", KEY_X, ACT_CHAR, 1},
        {"c", "C", KEY_C, ACT_CHAR, 1}, {"v", "V", KEY_V, ACT_CHAR, 1},
        {"b", "B", KEY_B, ACT_CHAR, 1}, {"n", "N", KEY_N, ACT_CHAR, 1},
        {"m", "M", KEY_M, ACT_CHAR, 1}, {",", "<", KEY_COMMA, ACT_CHAR, 1},
        {".", ">", KEY_DOT, ACT_CHAR, 1}, {"/", "?", KEY_SLASH, ACT_CHAR, 1},
        {"Shift", NULL, KEY_RIGHTSHIFT, ACT_SHIFT, 2.2},
    };
    /* row 4: Ctrl Sym Space Esc Enter */
    struct key r4[] = {
        {"Ctrl", NULL, KEY_LEFTCTRL, ACT_CTRL, 1.4},
        {"Sym", NULL, KEY_LEFTALT, ACT_SYM, 1.4},
        {"Space", NULL, KEY_SPACE, ACT_SPACE, 5.0},
        {"Esc", NULL, KEY_ESC, ACT_ESC, 1.2},
        {"Enter", NULL, KEY_ENTER, ACT_ENTER, 1.6},
    };

    struct key *rows[] = {r0, r1, r2, r3, r4};
    int counts[] = {14, 14, 13, 12, 5};
    for (int r = 0; r < L.nrows; r++) {
        L.ncols[r] = counts[r];
        memcpy(L.keys[r], rows[r], sizeof(struct key) * counts[r]);
        double total = 0;
        for (int i = 0; i < counts[r]; i++) total += L.keys[r][i].weight;
        int inner = scr_w - 2 * MARGIN - GAP * (counts[r] - 1);
        double cum = 0;
        int prev_end = MARGIN;
        for (int i = 0; i < counts[r]; i++) {
            int start = MARGIN + i * GAP + (int)((cum / total) * inner + 0.5);
            cum += L.keys[r][i].weight;
            int end = MARGIN + i * GAP + (int)((cum / total) * inner + 0.5);
            L.rect[r][i].x = start;
            L.rect[r][i].y = KB_Y + STATUS_H + r * ROW_H;
            L.rect[r][i].w = end - start;
            L.rect[r][i].h = KEY_HEIGHT;
            (void)prev_end;
        }
    }
}

static void render_osk(void)
{
    if (!visible) return;
    int bw = scr_w, bh = KB_H;
    memset(backbuf, 0, (size_t)bw * bh * sizeof(uint32_t));

    uint32_t c_bg = col(C_BG), c_status_bg = col(C_STATUS_BG), c_text = col(C_TEXT);
    buf_fill(backbuf, bw, 0, 0, bw, bh, 0, 0, bw, bh, c_bg);
    buf_fill(backbuf, bw, 0, 0, bw, STATUS_H, 0, 0, bw, bh, c_status_bg);

    /* status line */
    bool sh = shift_one || caps_lock || sym_layer;
    char left[64];
    snprintf(left, sizeof(left), "OSK %s%s%s%s",
             shift_one ? "SHIFT " : "",
             caps_lock ? "CAPS " : "",
             ctrl_latched ? "CTRL " : "",
             sym_layer ? "SYM" : "");
    if (!sh && !ctrl_latched) snprintf(left, sizeof(left), "OSK");
    uint32_t st = col(C_STATUS_TEXT);
    buf_text(backbuf, bw, 0, 0, bw, bh, 8, 4, left, 2,
             (shift_one || caps_lock || ctrl_latched || sym_layer) ? col(C_STATUS_ON) : st);
    const char *hint = "Menu hide  A=type B=del X=Tab Y=Space Start=Enter Sel=Ctrl";
    int hw = text_width(hint, 1);
    buf_text(backbuf, bw, 0, 0, bw, bh, bw - hw - 6, 8, hint, 1, st);

    for (int r = 0; r < L.nrows; r++) {
        for (int c = 0; c < L.ncols[r]; c++) {
            const struct key *k = &L.keys[r][c];
            const struct key_rect *rc = &L.rect[r][c];
            int x = rc->x, y = rc->y - KB_Y, w = rc->w, h = rc->h;
            bool selected = (r == cur_row && c == cur_col);
            bool mod = key_is_modifier(k->action) ||
                       (k->action == ACT_CAPS && caps_lock) ||
                       (k->action == ACT_CTRL && ctrl_latched) ||
                       (k->action == ACT_SYM && sym_layer);
            uint32_t bg;
            if (selected) bg = mod ? col(C_KEY_SEL_MOD) : col(C_KEY_SEL);
            else bg = mod ? col(C_KEY_MOD) : col(C_KEY);
            buf_fill(backbuf, bw, x, y, w, h, 0, 0, bw, bh, bg);
            uint32_t border = selected ? col(C_TEXT_SEL) : col(C_BORDER);
            int bwid = selected ? 2 : 1;
            buf_fill(backbuf, bw, x, y, w, bwid, 0, 0, bw, bh, border);
            buf_fill(backbuf, bw, x, y + h - bwid, w, bwid, 0, 0, bw, bh, border);
            buf_fill(backbuf, bw, x, y, bwid, h, 0, 0, bw, bh, border);
            buf_fill(backbuf, bw, x + w - bwid, y, bwid, h, 0, 0, bw, bh, border);

            bool shifted = false;
            const char *label = key_label(k, &shifted);
            (void)shifted;
            int scale = 2;
            int tw = text_width(label, scale);
            if (tw > w - 4) scale = 1;
            tw = text_width(label, scale);
            int tx = x + (w - tw) / 2;
            int ty = y + (h - 8 * scale) / 2 + (scale == 2 ? 1 : 0);
            buf_text(backbuf, bw, 0, 0, bw, bh, tx, ty, label, scale,
                     selected ? col(C_TEXT_SEL) : c_text);
        }
    }

    for (int y = 0; y < bh; y++) {
        memcpy(fb_mem + (size_t)(KB_Y + y) * finfo.line_length,
               (uint8_t *)(backbuf + (size_t)y * bw),
               (size_t)bw * (vinfo.bits_per_pixel / 8));
    }
    (void)c_text;
}

/* True when the visible framebuffer still holds the keyboard pixels.
 * Console output (e.g. a full-screen app exiting) can overwrite the
 * keyboard area directly, so the main loop periodically checks and
 * repaints it while the keyboard is logically open. */
static bool kb_fb_matches_backbuf(void)
{
    size_t bytespp = vinfo.bits_per_pixel / 8;
    for (int y = 0; y < KB_H; y++) {
        if (memcmp(fb_mem + (size_t)(KB_Y + y) * finfo.line_length,
                   (uint8_t *)(backbuf + (size_t)y * scr_w),
                   (size_t)scr_w * bytespp) != 0)
            return false;
    }
    return true;
}

static void init_fb(void)
{
    fb_fd = open(FB_DEV, O_RDWR);
    if (fb_fd < 0) { perror("open fb0"); exit(1); }
    if (ioctl(fb_fd, FBIOGET_VSCREENINFO, &vinfo) < 0) { perror("FBIOGET_VSCREENINFO"); exit(1); }
    if (ioctl(fb_fd, FBIOGET_FSCREENINFO, &finfo) < 0) { perror("FBIOGET_FSCREENINFO"); exit(1); }
    scr_w = vinfo.xres;
    scr_h = vinfo.yres;
    if (scr_w != 640 || scr_h != 480) {
        fprintf(stderr, "unexpected framebuffer %dx%d (expected 640x480)\n", scr_w, scr_h);
        exit(1);
    }
    if (vinfo.bits_per_pixel != 32) {
        fprintf(stderr, "unsupported bpp %u\n", vinfo.bits_per_pixel);
        exit(1);
    }
    fb_size = (size_t)finfo.line_length * scr_h;
    fb_mem = mmap(NULL, fb_size, PROT_READ | PROT_WRITE, MAP_SHARED, fb_fd, 0);
    if (fb_mem == MAP_FAILED) { perror("mmap fb0"); exit(1); }
    saved_kb = malloc((size_t)finfo.line_length * KB_H);
    saved_full_fb = malloc(fb_size);
    backbuf = malloc((size_t)scr_w * KB_H * sizeof(uint32_t));
    if (!saved_kb || !saved_full_fb || !backbuf) { perror("malloc"); exit(1); }
}

static void uinput_emit(uint16_t type, uint16_t code, int32_t value)
{
    struct input_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = type;
    ev.code = code;
    ev.value = value;
    if (write(ui_fd, &ev, sizeof(ev)) != (ssize_t)sizeof(ev)) {
        /* best effort: log once? */
    }
}

static void ui_sync(void)
{
    uinput_emit(EV_SYN, SYN_REPORT, 0);
}

static void init_uinput(void)
{
    ui_fd = open(UINPUT_DEV, O_WRONLY | O_NONBLOCK);
    if (ui_fd < 0) { perror("open uinput"); exit(1); }
    ioctl(ui_fd, UI_SET_EVBIT, EV_KEY);
    ioctl(ui_fd, UI_SET_EVBIT, EV_SYN);
    for (int k = 1; k < 249; k++) ioctl(ui_fd, UI_SET_KEYBIT, k);
    struct uinput_setup us;
    memset(&us, 0, sizeof(us));
    snprintf(us.name, sizeof(us.name), "rg40xxv-osk-fb");
    us.id.bustype = BUS_USB;
    us.id.vendor = 0x484b;
    us.id.product = 0x14df;
    us.id.version = 1;
    if (ioctl(ui_fd, UI_DEV_SETUP, &us) < 0) { perror("UI_DEV_SETUP"); exit(1); }
    if (ioctl(ui_fd, UI_DEV_CREATE) < 0) { perror("UI_DEV_CREATE"); exit(1); }
    usleep(250000);
}

static void ui_key(int code, int value)
{
    uinput_emit(EV_KEY, code, value);
    ui_sync();
}

static void send_combo(bool ctrl, bool shift, int code)
{
    if (ctrl) ui_key(KEY_LEFTCTRL, 1);
    if (shift) ui_key(KEY_LEFTSHIFT, 1);
    ui_key(code, 1);
    ui_key(code, 0);
    if (shift) ui_key(KEY_LEFTSHIFT, 0);
    if (ctrl) ui_key(KEY_LEFTCTRL, 0);
}

static void tty_reopen(void)
{
    int fd = open(tty_dev_path, O_RDWR | O_NOCTTY);
    if (fd < 0) return;
    if (tty_fd >= 0) close(tty_fd);
    tty_fd = fd;
}

static void tty_write(const char *s, size_t n)
{
    if (tty_fd < 0) tty_reopen();
    if (tty_fd < 0) return;
    ssize_t r = write(tty_fd, s, n);
    if (r < 0) {
        /* The console may have been hung up by agetty (vhangup) after the
         * service opened it during early boot.  Reopen once and retry. */
        tty_reopen();
        if (tty_fd >= 0) r = write(tty_fd, s, n);
    }
    (void)r;
}

/* Hide the fbcon cursor while the keyboard covers the lower screen rows.
 * Moving the cursor into the top 18 rows is not enough: the console may
 * redraw its cursor at the old position, leaving a block on the status bar.
 * DECCKM/DECTCEM (?25l) is honoured by the Linux console and keeps it hidden
 * until the keyboard is closed again. */
static void tty_set_cursor_visible(bool show)
{
    const char seq_hide[] = "\033[?25l";
    const char seq_show[] = "\033[?25h";
    if (show) tty_write(seq_show, sizeof(seq_show) - 1);
    else      tty_write(seq_hide, sizeof(seq_hide) - 1);
}

static bool get_cursor_pos(int *x, int *y)
{
    unsigned char hdr[4];
    if (vcsa_fd < 0) return false;
    if (pread(vcsa_fd, hdr, sizeof(hdr), 0) != (ssize_t)sizeof(hdr)) return false;
    *y = hdr[3];
    *x = hdr[2];
    return true;
}

static void tty_move_cursor_max(int x, int y, int max_y)
{
    char seq[32];
    if (y < 0) y = 0;
    if (y > max_y) y = max_y;
    if (x < 0) x = 0;
    if (x >= 80) x = 79;
    int n = snprintf(seq, sizeof(seq), "\033[%d;%dH", y + 1, x + 1);
    if (n > 0) tty_write(seq, (size_t)n);
}

static void tty_move_cursor(int x, int y)
{
    tty_move_cursor_max(x, y, 17);
}

static void tty_set_region(bool kb_open)
{
    if (kb_open) {
        /* Keep console output in the top 18 rows (288px); bottom 12 rows
         * (192px) are covered by the keyboard.  DECSTBM homes the cursor;
         * callers restore it (or redraw the prompt) afterwards. */
        const char seq[] = "\033[1;18r";
        tty_write(seq, sizeof(seq) - 1);
    } else {
        const char seq[] = "\033[r";
        tty_write(seq, sizeof(seq) - 1);
    }
}

static void grab_input(bool on)
{
    if (grabbed == on) return;
    int g = on ? 1 : 0;
    /* Only the gamepad is grabbed while the OSK is visible.  The volume
     * keys keep their normal system role and are never exclusive. */
    if (gp_fd >= 0) ioctl(gp_fd, EVIOCGRAB, &g);
    grabbed = on;
}

/* Repaint the bottom 18 rows of the 30-row console screen into the top 18
 * rows.  Used when the cursor/prompt was below y=288px so the shell view is
 * shifted up (not cleared) when the keyboard opens.  The console screen
 * memory is updated as well as the display, so console scrolling continues
 * correctly inside the top scroll region. */
static bool compress_shell_view(int *new_x, int *new_y)
{
    (void)new_x;
    if (vcsa_fd < 0) return false;
    unsigned char hdr[4];
    if (pread(vcsa_fd, hdr, sizeof(hdr), 0) != (ssize_t)sizeof(hdr)) return false;
    int rows = hdr[0], cols = hdr[1], cx = hdr[2];
    (void)cx;
    if (rows < 18 || cols <= 0) return false;
    int src = rows - 18;
    size_t rowbytes = (size_t)cols * 2;
    size_t part = (size_t)18 * rowbytes;
    unsigned char *buf = malloc(part);
    if (!buf) return false;
    off_t off = 4 + (off_t)src * (off_t)rowbytes;
    if (pread(vcsa_fd, buf, part, off) != (ssize_t)part) { free(buf); return false; }
    bool ok = pwrite(vcsa_fd, buf, part, 4) == (ssize_t)part;
    free(buf);
    if (!ok) return false;
    /* The caller passes the original cursor row (before DECSTBM homed it). */
    *new_y = *new_y - src;
    if (*new_y < 0) *new_y = 0;
    if (*new_y > 17) *new_y = 17;
    return true;
}

static void clear_bottom_console_memory(void)
{
    if (vcsa_fd < 0) return;
    unsigned char hdr[4];
    if (pread(vcsa_fd, hdr, sizeof(hdr), 0) != (ssize_t)sizeof(hdr)) return;
    int rows = hdr[0], cols = hdr[1];
    if (rows <= 18 || cols <= 0) return;
    int n = rows - 18;
    size_t rowbytes = (size_t)cols * 2;
    unsigned char *buf = malloc((size_t)n * rowbytes);
    if (!buf) return;
    for (int r = 0; r < n; r++) {
        for (int c = 0; c < cols; c++) {
            buf[(size_t)r * rowbytes + c * 2] = ' ';
            buf[(size_t)r * rowbytes + c * 2 + 1] = 0x07;
        }
    }
    (void)pwrite(vcsa_fd, buf, (size_t)n * rowbytes, 4 + (off_t)18 * (off_t)rowbytes);
    free(buf);
}

/* Whether the console rows hidden behind the keyboard still match the
 * screen snapshot taken when the keyboard opened.  Only in that case is
 * the saved framebuffer slice valid to copy back blindly. */
static bool bottom_rows_match_snapshot(void)
{
    if (!screen_snapshot_valid || !screen_before || vcsa_fd < 0) return false;
    if (screen_rows <= 18 || screen_cols <= 0) return false;
    size_t rowbytes = (size_t)screen_cols * 2;
    size_t part = (size_t)(screen_rows - 18) * rowbytes;
    unsigned char *cur = malloc(part);
    if (!cur) return false;
    bool same = pread(vcsa_fd, cur, part, 4 + (off_t)18 * rowbytes) == (ssize_t)part &&
                memcmp(cur, screen_before + (size_t)18 * rowbytes, part) == 0;
    free(cur);
    return same;
}

/* Redraw the keyboard-covered console rows from the current vcsa memory.
 * A full-screen app (btop etc.) may have cleared or changed the screen
 * while the keyboard was open, in which case restoring the old pixel
 * snapshot would resurrect stale content in the bottom rows. */
static void repaint_bottom_from_vcsa(void)
{
    if (vcsa_fd < 0) return;
    unsigned char hdr[4];
    if (pread(vcsa_fd, hdr, sizeof(hdr), 0) != (ssize_t)sizeof(hdr)) return;
    int rows = hdr[0], cols = hdr[1];
    if (rows <= 18 || cols <= 0) return;
    int nrows = rows - 18;
    size_t rowbytes = (size_t)cols * 2;
    size_t part = (size_t)nrows * rowbytes;
    unsigned char *buf = malloc(part);
    if (!buf) return;
    if (pread(vcsa_fd, buf, part, 4 + (off_t)18 * rowbytes) != (ssize_t)part) {
        free(buf);
        return;
    }
    size_t cap = 64 + (size_t)nrows * ((size_t)cols * 12 + 32);
    char *out = malloc(cap);
    if (!out) { free(buf); return; }
    size_t len = 0;
#define APPEND(...) do { \
        if (len < cap) { \
            int _n = snprintf(out + len, cap - len, __VA_ARGS__); \
            if (_n > 0) len += (size_t)_n; \
            if (len > cap) len = cap; \
        } \
    } while (0)
    APPEND("\033[?7l");
    for (int r = 0; r < nrows; r++) {
        APPEND("\033[%d;1H", 18 + r + 1);
        int cur_attr = -1;
        for (int c = 0; c < cols; c++) {
            unsigned char ch = buf[(size_t)r * rowbytes + (size_t)c * 2];
            unsigned char attr = buf[(size_t)r * rowbytes + (size_t)c * 2 + 1];
            if ((int)attr != cur_attr) {
                int fg = attr & 7;
                int bg = (attr >> 4) & 7;
                if (attr & 8) APPEND("\033[1;%d;%dm", 30 + fg, 40 + bg);
                else          APPEND("\033[0;%d;%dm", 30 + fg, 40 + bg);
                cur_attr = attr;
            }
            char tmp[2];
            tmp[0] = (ch >= 32 && ch < 127) ? (char)ch : ' ';
            tmp[1] = 0;
            APPEND("%s", tmp);
        }
    }
    APPEND("\033[0m\033[?7h");
#undef APPEND
    tty_write(out, len);
    free(out);
    free(buf);
}

static bool read_screen_content(unsigned char *buf)
{
    if (vcsa_fd < 0 || !buf) return false;
    unsigned char hdr[4];
    if (pread(vcsa_fd, hdr, sizeof(hdr), 0) != (ssize_t)sizeof(hdr)) return false;
    if (hdr[0] != screen_rows || hdr[1] != screen_cols) return false;
    return pread(vcsa_fd, buf, screen_content_size, 4) == (ssize_t)screen_content_size;
}

static bool write_screen_content(const unsigned char *buf)
{
    if (vcsa_fd < 0 || !buf) return false;
    return pwrite(vcsa_fd, buf, screen_content_size, 4) == (ssize_t)screen_content_size;
}

static void take_screen_snapshot(void)
{
    screen_snapshot_valid = false;
    if (vcsa_fd < 0) return;
    unsigned char hdr[4];
    if (pread(vcsa_fd, hdr, sizeof(hdr), 0) != (ssize_t)sizeof(hdr)) return;
    if (hdr[0] <= 0 || hdr[1] <= 0) return;
    screen_rows = hdr[0];
    screen_cols = hdr[1];
    orig_cx = hdr[2];
    orig_cy = hdr[3];
    size_t size = (size_t)screen_rows * screen_cols * 2;
    unsigned char *b = realloc(screen_before, size);
    unsigned char *c = realloc(screen_compressed, size);
    unsigned char *a = realloc(screen_after, size);
    if (!b || !c || !a) {
        free(b); free(c); free(a);
        screen_before = screen_compressed = screen_after = NULL;
        screen_content_size = 0;
        screen_after_valid = false;
        return;
    }
    screen_before = b;
    screen_compressed = c;
    screen_after = a;
    screen_after_valid = false;
    screen_content_size = size;
    if (pread(vcsa_fd, screen_before, size, 4) != (ssize_t)size) {
        screen_content_size = 0;
        return;
    }
    screen_snapshot_valid = true;
}

static bool capture_screen_after(int rows)
{
    screen_after_valid = false;
    if (vcsa_fd < 0 || !screen_after || screen_cols <= 0 || rows <= 0)
        return false;
    unsigned char hdr[4];
    if (pread(vcsa_fd, hdr, sizeof(hdr), 0) != (ssize_t)sizeof(hdr)) return false;
    if (hdr[0] != rows || hdr[1] != screen_cols) return false;
    size_t size = (size_t)rows * (size_t)screen_cols * 2;
    if (size > screen_content_size) return false;
    if (pread(vcsa_fd, screen_after, size, 4) != (ssize_t)size) return false;
    screen_after_valid = true;
    return true;
}

static bool screen_unchanged_since_show(void)
{
    if (!screen_snapshot_valid || !screen_after_valid || !screen_after ||
        vcsa_fd < 0 || screen_cols <= 0)
        return false;
    int rows = resized_on_show ? KB_ROWS : screen_rows;
    if (rows <= 0) return false;
    size_t size = (size_t)rows * (size_t)screen_cols * 2;
    if (size > screen_content_size) return false;
    unsigned char hdr[4];
    if (pread(vcsa_fd, hdr, sizeof(hdr), 0) != (ssize_t)sizeof(hdr)) return false;
    if (hdr[0] != rows || hdr[1] != screen_cols) return false;
    unsigned char *cur = malloc(size);
    if (!cur) return false;
    bool same = pread(vcsa_fd, cur, size, 4) == (ssize_t)size &&
                memcmp(cur, screen_after, size) == 0;
    free(cur);
    return same;
}

static void show_osk(bool reset_pos)
{
    if (visible) return;
    int cx = 0, cy = 0;
    tty_reopen();
    tty_set_cursor_visible(false);
    bool have_cursor = get_cursor_pos(&cx, &cy);
    take_screen_snapshot();
    memcpy(saved_kb, fb_mem + (size_t)KB_Y * finfo.line_length,
           (size_t)finfo.line_length * KB_H);
    if (saved_full_fb) memcpy(saved_full_fb, fb_mem, fb_size);
    winsize_saved = false;
    resized_on_show = false;
    if (tty_fd >= 0 && ioctl(tty_fd, TIOCGWINSZ, &orig_winsize) == 0) {
        winsize_saved = true;
        if (orig_winsize.ws_row > KB_ROWS) resized_on_show = true;
    }
    tty_set_region(true);
    cleared_on_show = false;
    compressed_on_show = false;
    if (have_cursor) {
        if (cy >= KB_ROWS) {
            /* Retract the shell view into the top 18 rows before shrinking
             * the console: copy the last 18 console rows up and put the
             * cursor at its shifted row.  Full-screen apps get SIGWINCH
             * from TIOCSWINSZ and redraw their complete UI in 18 rows. */
            int nx = cx, ny = cy;
            usleep(10000);
            if (compress_shell_view(&nx, &ny)) {
                compressed_on_show = true;
                tty_move_cursor(nx, ny);
            } else {
                /* Fallback when /dev/vcsa is unavailable: make readline
                 * redraw its prompt at the top of the region. */
                send_combo(true, false, KEY_L);
                cleared_on_show = true;
            }
        } else {
            tty_move_cursor(cx, cy);
        }
    }
    if (resized_on_show) {
        struct winsize ws = orig_winsize;
        ws.ws_row = KB_ROWS;
        ws.ws_ypixel = KB_Y;
        if (ioctl(tty_fd, TIOCSWINSZ, &ws) != 0) {
            resized_on_show = false;
        } else {
            /* Give SIGWINCH handlers (htop/btop/top) time to repaint their
             * 18-row layout before recording the post-show screen. */
            usleep(60000);
        }
    }
    screen_after_valid = false;
    if (resized_on_show && screen_snapshot_valid) {
        (void)capture_screen_after(KB_ROWS);
    } else if ((compressed_on_show || cleared_on_show) && screen_snapshot_valid) {
        screen_after_valid = read_screen_content(screen_after);
    }
    grab_input(true);
    visible = true;
    held_dpad = -1;
    reset_sticks();
    if (reset_pos) { cur_row = 0; cur_col = 0; }
    render_osk();
    fprintf(stderr, "show %dx%d cursor=%d,%d%s%s%s\n", scr_w, scr_h, cx, cy,
            compressed_on_show ? " compressed" : "",
            cleared_on_show ? " cleared" : "",
            resized_on_show ? " resized" : "");
}

static void hide_osk(void)
{
    if (!visible) return;
    int cx = 0, cy = 0;
    tty_reopen();
    bool have_cursor = get_cursor_pos(&cx, &cy);
    bool restored_layout = false;
    bool unchanged = screen_unchanged_since_show();

    if (resized_on_show) {
        if (!unchanged) {
            /* Don't leave stale keyboard pixels behind if the console does
             * not repaint the new rows itself.  Do this before restoring
             * the row count so a full-screen app redrawing on SIGWINCH is
             * not overwritten afterwards. */
            memset(fb_mem + (size_t)KB_Y * finfo.line_length, 0,
                   (size_t)finfo.line_length * KB_H);
        }
        if (winsize_saved) (void)ioctl(tty_fd, TIOCSWINSZ, &orig_winsize);
        resized_on_show = false;
        /* Reset the scroll region only after the console is 30 rows again,
         * otherwise the VT would set the region to 1..18. */
        tty_set_region(false);
        if (unchanged) {
            /* Nothing changed while open: restore the pre-keyboard screen
             * and 30-row cursor layout exactly. */
            (void)write_screen_content(screen_before);
            if (saved_full_fb) memcpy(fb_mem, saved_full_fb, fb_size);
            tty_move_cursor_max(orig_cx, orig_cy,
                                screen_rows > 0 ? screen_rows - 1 : 29);
            restored_layout = true;
        } else {
            /* Output appeared while open (or a full-screen app is still
             * running): rows 18..29 were created blank by the resize.
             * Full-screen apps repaint all 30 rows on SIGWINCH; for a shell
             * the view stays at the top with the keyboard rows cleared. */
            if (have_cursor) tty_move_cursor(cx, cy);
        }
    } else if (compressed_on_show || cleared_on_show) {
        if (unchanged) {
            /* Nothing changed while open: restore the pre-keyboard screen
             * and 30-row cursor layout exactly. */
            tty_set_region(false);
            (void)write_screen_content(screen_before);
            if (saved_full_fb) memcpy(fb_mem, saved_full_fb, fb_size);
            tty_move_cursor_max(orig_cx, orig_cy,
                                screen_rows > 0 ? screen_rows - 1 : 29);
            restored_layout = true;
        } else {
            /* The user typed/output appeared while open: keep the shell
             * view at the top and blank the rows that were under the OSK. */
            clear_bottom_console_memory();
            memset(fb_mem + (size_t)KB_Y * finfo.line_length, 0,
                   (size_t)finfo.line_length * KB_H);
            tty_set_region(false);
            if (have_cursor) tty_move_cursor(cx, cy);
        }
    } else {
        bool same = bottom_rows_match_snapshot();
        tty_set_region(false);
        if (same) {
            memcpy(fb_mem + (size_t)KB_Y * finfo.line_length, saved_kb,
                   (size_t)finfo.line_length * KB_H);
        } else {
            repaint_bottom_from_vcsa();
        }
        if (have_cursor) tty_move_cursor(cx, cy);
    }
    tty_set_cursor_visible(true);
    visible = false;
    held_dpad = -1;
    reset_sticks();
    grab_input(false);
    fprintf(stderr, "hide%s\n", restored_layout ? " restored" : "");
}

static void clear_one_shots(void)
{
    shift_one = false;
    ctrl_latched = false;
    last_shift_ms = 0;
}

static void press_current(void)
{
    const struct key *k = &L.keys[cur_row][cur_col];
    bool sh = shift_one || caps_lock || sym_layer;
    switch (k->action) {
    case ACT_CHAR:
        send_combo(ctrl_latched, sh && k->shift_label, k->code);
        clear_one_shots();
        break;
    case ACT_ESC:
        send_combo(ctrl_latched, false, KEY_ESC);
        clear_one_shots();
        break;
    case ACT_BACKSPACE:
        send_combo(ctrl_latched, false, KEY_BACKSPACE);
        clear_one_shots();
        break;
    case ACT_TAB:
        send_combo(ctrl_latched, sh, KEY_TAB);
        clear_one_shots();
        break;
    case ACT_ENTER:
        send_combo(ctrl_latched, false, KEY_ENTER);
        clear_one_shots();
        break;
    case ACT_SPACE:
        send_combo(ctrl_latched, false, KEY_SPACE);
        clear_one_shots();
        break;
    case ACT_CTRL:
        ctrl_latched = !ctrl_latched;
        last_shift_ms = 0;
        break;
    case ACT_SYM:
        sym_layer = !sym_layer;
        last_shift_ms = 0;
        break;
    case ACT_CAPS:
        caps_lock = !caps_lock;
        shift_one = false;
        last_shift_ms = 0;
        break;
    case ACT_SHIFT:
        break;
    }
    render_osk();
}

static void toggle_shift(void)
{
    int64_t now = now_ms();
    if (last_shift_ms && now - last_shift_ms < DOUBLE_TAP_MS) {
        caps_lock = !caps_lock;
        shift_one = false;
    } else if (caps_lock) {
        caps_lock = false;
        shift_one = false;
    } else {
        shift_one = !shift_one;
    }
    last_shift_ms = now;
    render_osk();
}

static void toggle_sym(void)
{
    sym_layer = !sym_layer;
    last_shift_ms = 0;
    render_osk();
}

static void move_selection(int dx, int dy)
{
    int nr = cur_row, nc = cur_col;
    if (dx) {
        nc = cur_col + dx;
        if (nc < 0) nc = 0;
        if (nc >= L.ncols[nr]) nc = L.ncols[nr] - 1;
    }
    if (dy) {
        nr = cur_row + dy;
        if (nr < 0) nr = 0;
        if (nr >= L.nrows) nr = L.nrows - 1;
        if (nr != cur_row) {
            int center = L.rect[cur_row][cur_col].x + L.rect[cur_row][cur_col].w / 2;
            int best = 0, bestd = 1 << 30;
            for (int i = 0; i < L.ncols[nr]; i++) {
                int c2 = L.rect[nr][i].x + L.rect[nr][i].w / 2;
                int d = c2 > center ? c2 - center : center - c2;
                if (d < bestd) { bestd = d; best = i; }
            }
            nc = best;
        }
    }
    if (nr != cur_row || nc != cur_col) {
        cur_row = nr;
        cur_col = nc;
        render_osk();
    }
}

static void send_named(int code)
{
    send_combo(ctrl_latched, false, code);
    clear_one_shots();
    render_osk();
}

static void dpad_move(int code)
{
    switch (code) {
    case PAD_DPAD_UP:    move_selection(0, -1); break;
    case PAD_DPAD_DOWN:  move_selection(0, 1); break;
    case PAD_DPAD_LEFT:  move_selection(-1, 0); break;
    case PAD_DPAD_RIGHT: move_selection(1, 0); break;
    default: break;
    }
}

static int dpad_to_arrow(int code)
{
    switch (code) {
    case PAD_DPAD_UP:    return KEY_UP;
    case PAD_DPAD_DOWN:  return KEY_DOWN;
    case PAD_DPAD_LEFT:  return KEY_LEFT;
    case PAD_DPAD_RIGHT: return KEY_RIGHT;
    default: return 0;
    }
}

static int stick_to_arrow(int code, int dir)
{
    if (code == ABS_X || code == ABS_RX)
        return dir < 0 ? KEY_LEFT : KEY_RIGHT;
    return dir < 0 ? KEY_UP : KEY_DOWN;
}

static void stick_move_selection(int code, int dir)
{
    if (code == ABS_X || code == ABS_RX)
        move_selection(dir, 0);
    else
        move_selection(0, dir);
}

static void inject_arrow_key(int key)
{
    send_combo(ctrl_latched, false, key);
    clear_one_shots();
    if (visible) render_osk();
}

static void handle_gamepad_key(int code, int value)
{
    if (code >= PAD_DPAD_UP && code <= PAD_DPAD_RIGHT) {
        if (value == 0) {
            if (code == held_dpad) held_dpad = -1;
        } else if (value == 1) {
            if (!control_swapped) {
                if (!visible) return;
                held_dpad = code;
                next_repeat_ms = now_ms() + REPEAT_DELAY_MS;
                dpad_move(code);
            } else {
                held_dpad = code;
                next_repeat_ms = now_ms() + REPEAT_DELAY_MS;
                inject_arrow_key(dpad_to_arrow(code));
            }
        }
        return;
    }
    if (value != 1) return;
    if (code == PAD_L3 || code == PAD_R3) {
        control_swapped = !control_swapped;
        held_dpad = -1;
        reset_sticks();
        fprintf(stderr, "controls %s\n", control_swapped ? "swapped" : "default");
        return;
    }
    if (code == PAD_MENU) {
        if (visible) hide_osk();
        else show_osk(false);
        return;
    }
    if (!visible) return;
    switch (code) {
    case PAD_A:       press_current(); break;
    case PAD_B:       send_named(KEY_BACKSPACE); break;
    case PAD_X:       send_named(KEY_TAB); break;
    case PAD_Y:       send_named(KEY_SPACE); break;
    case PAD_START:   send_named(KEY_ENTER); break;
    case PAD_SELECT:  ctrl_latched = !ctrl_latched; last_shift_ms = 0; render_osk(); break;
    case PAD_L1:      toggle_shift(); break;
    case PAD_R1:      toggle_sym(); break;
    case PAD_L2:      send_named(KEY_ESC); break;
    case PAD_R2:      send_named(KEY_DELETE); break;
    default: break;
    }
}

static void init_sticks(void)
{
    for (int i = 0; i < NSTICK; i++) {
        struct input_absinfo ai;
        memset(&ai, 0, sizeof(ai));
        if (ioctl(gp_fd, EVIOCGABS(sticks[i].code), &ai) == 0 && ai.maximum > ai.minimum) {
            sticks[i].min = ai.minimum;
            sticks[i].max = ai.maximum;
            sticks[i].center = (ai.minimum + ai.maximum) / 2;
            sticks[i].half = (ai.maximum - ai.minimum) / 2;
            sticks[i].dir = 0;
        }
    }
}

static void handle_gamepad_abs(int code, int value)
{
    if (control_swapped && !visible) return;
    for (int i = 0; i < NSTICK; i++) {
        struct stick_state *st = &sticks[i];
        if (st->code != code || st->half <= 0) continue;
        int delta = value - st->center;
        int high = st->half * 55 / 100;
        int low = st->half * 25 / 100;
        int nd = st->dir;
        if (delta > high) nd = 1;
        else if (delta < -high) nd = -1;
        else if (delta > -low && delta < low) nd = 0;
        /* In the hysteresis band keep the previous direction. */
        if (nd == st->dir) continue;
        st->dir = nd;
        if (nd != 0) {
            st->next_repeat_ms = now_ms() + STICK_DELAY_MS;
            if (control_swapped)
                stick_move_selection(code, nd);
            else
                inject_arrow_key(stick_to_arrow(code, nd));
        }
    }
}

static void run_volume_helper(const char *arg)
{
    const char *helper = getenv("RG40XXV_VOLUME_HELPER");
    if (!helper || !*helper) helper = "/usr/local/bin/rg40xxv-volume";
    pid_t pid = fork();
    if (pid == 0) {
        execl(helper, helper, arg, (char *)NULL);
        _exit(127);
    }
    if (pid > 0) {
        int st;
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) { }
    }
}

static void handle_volume_key(int code, int value)
{
    if (value != 1) return;
    if (code == KEY_VOLUMEUP) run_volume_helper("5%+");
    else if (code == KEY_VOLUMEDOWN) run_volume_helper("5%-");
    else if (code == KEY_MUTE) run_volume_helper("toggle");
}

static void read_events(int fd, bool gamepad)
{
    struct input_event ev;
    for (;;) {
        ssize_t n = read(fd, &ev, sizeof(ev));
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            if (errno == EINTR) continue;
            break;
        }
        if (n != (ssize_t)sizeof(ev)) break;
        if (gamepad && ev.type == EV_ABS) {
            handle_gamepad_abs(ev.code, ev.value);
            continue;
        }
        if (ev.type != EV_KEY) continue;
        if (gamepad) handle_gamepad_key(ev.code, ev.value);
        else handle_volume_key(ev.code, ev.value);
    }
}

static void on_signal(int sig)
{
    if (sig == SIGUSR1) toggle_req = 1;
    else stop_req = 1;
}

static void cleanup(void)
{
    if (visible) hide_osk();
    /* hide_osk() already restored the full-screen scroll region and cursor.
     * Do not send ESC[r again here: it would home the cursor even when the
     * keyboard was already hidden. */
    if (tty_fd >= 0) { close(tty_fd); tty_fd = -1; }
    if (ui_fd >= 0) {
        ioctl(ui_fd, UI_DEV_DESTROY);
        close(ui_fd);
        ui_fd = -1;
    }
    if (gp_fd >= 0) close(gp_fd);
    if (vol_fd >= 0) close(vol_fd);
    if (vcsa_fd >= 0) close(vcsa_fd);
    if (fb_mem && fb_mem != MAP_FAILED) munmap(fb_mem, fb_size);
    if (fb_fd >= 0) close(fb_fd);
    free(saved_kb);
    free(saved_full_fb);
    free(screen_before);
    free(screen_compressed);
    free(screen_after);
    free(backbuf);
}

static void usage(const char *p)
{
    fprintf(stderr, "usage: %s [--show] [--gamepad PATH] [--volume PATH] [--tty PATH]\n", p);
}

int main(int argc, char **argv)
{
    const char *gp_path = GAMEPAD_DEV;
    const char *vol_path = VOLUME_DEV;
    const char *tty_path = TTY_DEV;
    bool start_shown = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--show")) start_shown = true;
        else if (!strcmp(argv[i], "--gamepad") && i + 1 < argc) gp_path = argv[++i];
        else if (!strcmp(argv[i], "--volume") && i + 1 < argc) vol_path = argv[++i];
        else if (!strcmp(argv[i], "--tty") && i + 1 < argc) tty_path = argv[++i];
        else { usage(argv[0]); return 2; }
    }
    tty_dev_path = tty_path;

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
    sigaction(SIGUSR1, &sa, NULL);

    init_fb();
    build_layout();
    init_uinput();

    tty_fd = open(tty_path, O_RDWR | O_NOCTTY);
    if (tty_fd < 0) { perror("open tty"); exit(1); }
    {
        const char *base = strrchr(tty_path, '/');
        base = base ? base + 1 : tty_path;
        if (!strncmp(base, "tty", 3) && base[3]) {
            char vcsa[64];
            snprintf(vcsa, sizeof(vcsa), "/dev/vcsa%s", base + 3);
            vcsa_fd = open(vcsa, O_RDWR);
        }
    }
    gp_fd = open(gp_path, O_RDONLY | O_NONBLOCK);
    if (gp_fd < 0) { perror("open gamepad"); exit(1); }
    init_sticks();
    vol_fd = open(vol_path, O_RDONLY | O_NONBLOCK);
    if (vol_fd < 0) { perror("open volume keys"); exit(1); }

    if (start_shown) show_osk(true);
    fprintf(stderr, "ready pid=%d gamepad=%s volume=%s tty=%s\n",
            getpid(), gp_path, vol_path, tty_path);

    while (!stop_req) {
        if (toggle_req) {
            toggle_req = 0;
            if (visible) hide_osk();
            else show_osk(false);
        }
        if (visible && !kb_fb_matches_backbuf()) render_osk();
        int64_t now = now_ms();
        int timeout = visible ? 100 : 500;
        if (held_dpad >= 0) {
            int64_t rem = next_repeat_ms - now;
            if (rem < 0) rem = 0;
            if (rem < timeout) timeout = (int)rem;
        }
        for (int i = 0; i < NSTICK; i++) {
            if (sticks[i].dir == 0) continue;
            int64_t rem = sticks[i].next_repeat_ms - now;
            if (rem < 0) rem = 0;
            if (rem < timeout) timeout = (int)rem;
        }
        struct pollfd pfds[2];
        nfds_t nfds = 0;
        pfds[nfds].fd = gp_fd; pfds[nfds].events = POLLIN; nfds++;
        if (vol_fd >= 0) { pfds[nfds].fd = vol_fd; pfds[nfds].events = POLLIN; nfds++; }
        int pr = poll(pfds, nfds, timeout);
        if (pr > 0) {
            if (pfds[0].revents & POLLIN) read_events(gp_fd, true);
            if (nfds > 1 && (pfds[1].revents & POLLIN)) read_events(vol_fd, false);
        }
        now = now_ms();
        if (toggle_req) continue;
        if (visible && !kb_fb_matches_backbuf()) render_osk();
        if (held_dpad >= 0 && now >= next_repeat_ms) {
            if (control_swapped)
                inject_arrow_key(dpad_to_arrow(held_dpad));
            else if (visible)
                dpad_move(held_dpad);
            next_repeat_ms = now + REPEAT_RATE_MS;
        }
        if (!control_swapped || visible) {
            for (int i = 0; i < NSTICK; i++) {
                struct stick_state *st = &sticks[i];
                if (st->dir == 0 || now < st->next_repeat_ms) continue;
                st->next_repeat_ms = now + STICK_RATE_MS;
                if (control_swapped)
                    stick_move_selection(st->code, st->dir);
                else
                    inject_arrow_key(stick_to_arrow(st->code, st->dir));
            }
        }
    }
    cleanup();
    return 0;
}
