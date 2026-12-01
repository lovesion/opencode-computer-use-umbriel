/*
 * cu-vp — minimal zwlr_virtual_pointer_v1 client.
 *
 * Wayland 没有全局注入 API；wlroots 系的合成器（Umbriel / sway / Hyprland …）
 * 会导出 zwlr_virtual_pointer-unstable-v1，这条路径可以直接给出「绝对坐标」，
 * 不受指针加速影响 —— 比 uinput 相对位移好标定得多。
 *
 * 用法：
 *   cu-vp abs X Y [EXTENT_W EXTENT_H]   绝对移动到逻辑坐标（默认取全屏布局尺寸）
 *   cu-vp rel DX DY                     相对移动
 *   cu-vp button BTN DOWN|UP            BTN: left|right|middle
 *   cu-vp click BTN [COUNT]
 *   cu-vp scroll [VERT|HORZ] CLICKS     正数向下/右，负数向上/左
 *
 * 退出码：0 正常；1 出错（没有合成器 / 没有该协议）。
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <wayland-client.h>

#include "wlr-virtual-pointer-unstable-v1-client-protocol.h"

static struct wl_display *display;
static struct wl_registry *registry;
static struct zwlr_virtual_pointer_manager_v1 *manager;
static struct wl_seat *seat;

static void reg_global(void *data, struct wl_registry *reg, uint32_t name,
                       const char *iface, uint32_t version) {
    (void)data;
    if (strcmp(iface, zwlr_virtual_pointer_manager_v1_interface.name) == 0) {
        manager = wl_registry_bind(reg, name,
                                   &zwlr_virtual_pointer_manager_v1_interface,
                                   version < 2 ? version : 2);
    } else if (strcmp(iface, wl_seat_interface.name) == 0 && !seat) {
        seat = wl_registry_bind(reg, name, &wl_seat_interface,
                                version < 1 ? version : 1);
    }
}

static void reg_global_remove(void *data, struct wl_registry *reg, uint32_t name) {
    (void)data; (void)reg; (void)name;
}

static const struct wl_registry_listener reg_listener = {
    .global = reg_global,
    .global_remove = reg_global_remove,
};

static void sleep_ms(int ms) {
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };
    nanosleep(&ts, NULL);
}

static uint32_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

static uint32_t parse_button(const char *s) {
    if (!strcmp(s, "left") || !strcmp(s, "l") || !strcmp(s, "1")) return 0x110;
    if (!strcmp(s, "right") || !strcmp(s, "r") || !strcmp(s, "3")) return 0x111;
    if (!strcmp(s, "middle") || !strcmp(s, "m") || !strcmp(s, "2")) return 0x112;
    fprintf(stderr, "cu-vp: 未知按钮 %s\n", s);
    exit(2);
}

static void die(const char *msg) {
    fprintf(stderr, "cu-vp: %s\n", msg);
    exit(1);
}

int main(int argc, char **argv) {
    if (argc < 2) die("缺少子命令（abs/rel/click/button/scroll）");

    display = wl_display_connect(NULL);
    if (!display) die("连不上 Wayland（WAYLAND_DISPLAY 没设或用错？）");
    registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &reg_listener, NULL);
    wl_display_roundtrip(display);
    if (!manager) die("合成器没有导出 zwlr_virtual_pointer_manager_v1");

    struct zwlr_virtual_pointer_v1 *vp =
        zwlr_virtual_pointer_manager_v1_create_virtual_pointer(manager, seat);
    wl_display_roundtrip(display);

    const char *cmd = argv[1];
    if (!strcmp(cmd, "abs")) {
        if (argc < 6) die("abs 需要 X Y EXTENT_W EXTENT_H");
        uint32_t x = (uint32_t)strtol(argv[2], NULL, 10);
        uint32_t y = (uint32_t)strtol(argv[3], NULL, 10);
        uint32_t ew = (uint32_t)strtol(argv[4], NULL, 10);
        uint32_t eh = (uint32_t)strtol(argv[5], NULL, 10);
        if (!ew || !eh) die("abs 需要正的 EXTENT_W EXTENT_H");
        zwlr_virtual_pointer_v1_motion_absolute(vp, now_ms(), x, y, ew, eh);
        zwlr_virtual_pointer_v1_frame(vp);
    } else if (!strcmp(cmd, "rel")) {
        if (argc < 4) die("rel 需要 DX DY");
        double dx = strtod(argv[2], NULL), dy = strtod(argv[3], NULL);
        zwlr_virtual_pointer_v1_motion(vp, now_ms(),
                                       wl_fixed_from_double(dx),
                                       wl_fixed_from_double(dy));
        zwlr_virtual_pointer_v1_frame(vp);
    } else if (!strcmp(cmd, "button")) {
        if (argc < 4) die("button 需要 BTN DOWN|UP");
        uint32_t btn = parse_button(argv[2]);
        uint32_t state = (!strcmp(argv[3], "down") || !strcmp(argv[3], "1"))
                             ? WL_POINTER_BUTTON_STATE_PRESSED
                             : WL_POINTER_BUTTON_STATE_RELEASED;
        zwlr_virtual_pointer_v1_button(vp, now_ms(), btn, state);
        zwlr_virtual_pointer_v1_frame(vp);
    } else if (!strcmp(cmd, "click")) {
        if (argc < 3) die("click 需要 BTN [COUNT]");
        uint32_t btn = parse_button(argv[2]);
        int count = argc > 3 ? atoi(argv[3]) : 1;
        for (int i = 0; i < count; i++) {
            zwlr_virtual_pointer_v1_button(vp, now_ms(), btn,
                                           WL_POINTER_BUTTON_STATE_PRESSED);
            zwlr_virtual_pointer_v1_frame(vp);
            wl_display_flush(display);
            sleep_ms(20);
            zwlr_virtual_pointer_v1_button(vp, now_ms(), btn,
                                           WL_POINTER_BUTTON_STATE_RELEASED);
            zwlr_virtual_pointer_v1_frame(vp);
            wl_display_flush(display);
            sleep_ms(20);
        }
    } else if (!strcmp(cmd, "drag")) {
        /* drag X1 Y1 X2 Y2 EXTENT_W EXTENT_H [STEPS] —— 必须在同一个连接里做完：
         * 每次新建粗瞄设备会丢掉「按住时」的位置上下文，中途换进程会拖不动。 */
        if (argc < 8) die("drag 需要 X1 Y1 X2 Y2 EXTENT_W EXTENT_H [STEPS]");
        long x1 = strtol(argv[2], NULL, 10), y1 = strtol(argv[3], NULL, 10);
        long x2 = strtol(argv[4], NULL, 10), y2 = strtol(argv[5], NULL, 10);
        uint32_t ew = (uint32_t)strtol(argv[6], NULL, 10);
        uint32_t eh = (uint32_t)strtol(argv[7], NULL, 10);
        int steps = argc > 8 ? atoi(argv[8]) : 8;
        if (!ew || !eh) die("drag 需要正的 EXTENT_W EXTENT_H");
        if (steps < 1) steps = 1;

        zwlr_virtual_pointer_v1_motion_absolute(vp, now_ms(), (uint32_t)x1, (uint32_t)y1, ew, eh);
        zwlr_virtual_pointer_v1_frame(vp);
        wl_display_flush(display);
        sleep_ms(120);
        zwlr_virtual_pointer_v1_button(vp, now_ms(), 0x110, WL_POINTER_BUTTON_STATE_PRESSED);
        zwlr_virtual_pointer_v1_frame(vp);
        wl_display_flush(display);
        sleep_ms(120);
        for (int i = 1; i <= steps; i++) {
            long x = x1 + (x2 - x1) * i / steps;
            long y = y1 + (y2 - y1) * i / steps;
            zwlr_virtual_pointer_v1_motion_absolute(vp, now_ms(), (uint32_t)x, (uint32_t)y, ew, eh);
            zwlr_virtual_pointer_v1_frame(vp);
            wl_display_flush(display);
            sleep_ms(30);
        }
        sleep_ms(120);
        zwlr_virtual_pointer_v1_button(vp, now_ms(), 0x110, WL_POINTER_BUTTON_STATE_RELEASED);
        zwlr_virtual_pointer_v1_frame(vp);
        wl_display_flush(display);
        sleep_ms(60);
    } else if (!strcmp(cmd, "scroll")) {
        const char *how = argc > 2 ? argv[2] : "vert";
        int clicks = argc > 3 ? atoi(argv[3]) : 3;
        uint32_t axis = (!strcmp(how, "horz") || !strcmp(how, "horizontal"))
                            ? WL_POINTER_AXIS_HORIZONTAL_SCROLL
                            : WL_POINTER_AXIS_VERTICAL_SCROLL;
        double step = clicks >= 0 ? 15.0 : -15.0;  /* 15 ≈ 一格滚轮 */
        int n = clicks >= 0 ? clicks : -clicks;
        zwlr_virtual_pointer_v1_axis_source(vp, WL_POINTER_AXIS_SOURCE_WHEEL);
        for (int i = 0; i < n; i++) {
            zwlr_virtual_pointer_v1_axis_discrete(vp, now_ms(), axis,
                                                  wl_fixed_from_double(step),
                                                  clicks >= 0 ? 1 : -1);
            zwlr_virtual_pointer_v1_axis(vp, now_ms(), axis,
                                         wl_fixed_from_double(step));
            zwlr_virtual_pointer_v1_frame(vp);
            wl_display_flush(display);
            sleep_ms(30);
        }
        zwlr_virtual_pointer_v1_axis_stop(vp, now_ms(), axis);
        zwlr_virtual_pointer_v1_frame(vp);
    } else {
        die("未知子命令（abs/rel/click/button/scroll）");
    }

    wl_display_roundtrip(display);
    wl_display_flush(display);
    sleep_ms(30);
    zwlr_virtual_pointer_v1_destroy(vp);
    zwlr_virtual_pointer_manager_v1_destroy(manager);
    wl_display_roundtrip(display);
    wl_display_disconnect(display);
    return 0;
}
