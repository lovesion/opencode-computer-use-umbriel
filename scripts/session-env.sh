#!/usr/bin/env bash
# 输出当前图形会话的环境变量（export 形式），供 agent shell 通过 eval 引入：
#
#   eval "$(session-env.sh)"
#   kscreen-doctor --dpms off
#
# 原理：agent 的 shell 不在桌面会话里，自身没有 DISPLAY/WAYLAND_DISPLAY 等。
# 从会话进程的 /proc/<pid>/environ 里取真实值。
#
# 用法：
#   session-env.sh          # 打印 export 语句（eval 用）
#   session-env.sh --show   # 只做人看的摘要
#
# 退出码：0 找到会话；1 没找到图形会话进程。

set -u

# 按优先级挑一个"一定在会话里"的进程：桌面壳 > 合成器 > 会话管理
# 必须能读 /proc/<pid>/environ：有些合成器（如 kwin_wayland）设了 non-dumpable，
# environ 读不到，于是退回 plasmashell / ksmserver 这类进程。
pick_pid() {
    local name pid
    for name in noctalia umbriel plasmashell gnome-shell kwin_wayland kwin_x11 sway Hyprland ksmserver xfce4-session Xwayland; do
        for pid in $(pgrep -x -- "$name" 2>/dev/null); do
            if [ -r "/proc/$pid/environ" ] && head -c1 "/proc/$pid/environ" >/dev/null 2>&1; then
                printf '%s\n%s\n' "$pid" "$name"
                return 0
            fi
        done
    done
    return 1
}

# 会话是 Wayland 吗？看合成器进程，而不是看 DISPLAY
is_wayland_session() {
    pgrep -x umbriel >/dev/null 2>&1 && return 0
    pgrep -x kwin_wayland >/dev/null 2>&1 && return 0
    pgrep -x sway >/dev/null 2>&1 && return 0
    pgrep -x Hyprland >/dev/null 2>&1 && return 0
    pgrep -x gnome-shell >/dev/null 2>&1 && [ -z "${DISPLAY:-}" ] && return 0
    return 1
}

mapfile -t found < <(pick_pid)
PID=${found[0]:-}
PROC=${found[1]:-}
[ -n "$PID" ] || { echo "session-env: 没有找到图形会话进程" >&2; exit 1; }

getenv_of() { tr '\0' '\n' <"/proc/$PID/environ" 2>/dev/null | sed -n "s/^$1=//p" | head -1; }

XDG_RUNTIME_DIR=$(getenv_of XDG_RUNTIME_DIR)
[ -z "${XDG_RUNTIME_DIR:-}" ] && [ -d "/run/user/$(id -u)" ] && XDG_RUNTIME_DIR="/run/user/$(id -u)"
WAYLAND_DISPLAY=$(getenv_of WAYLAND_DISPLAY)
DISPLAY=$(getenv_of DISPLAY)
XAUTHORITY=$(getenv_of XAUTHORITY)
DBUS_SESSION_BUS_ADDRESS=$(getenv_of DBUS_SESSION_BUS_ADDRESS)
[ -z "${DBUS_SESSION_BUS_ADDRESS:-}" ] && [ -n "${XDG_RUNTIME_DIR:-}" ] && \
    DBUS_SESSION_BUS_ADDRESS="unix:path=$XDG_RUNTIME_DIR/bus"

# 会话类型：优先看环境变量；再用合成器进程判断。
# who / DISPLAY 里的 (:1) 只是 Xwayland，并不能说明是 X11 会话。
XDG_SESSION_TYPE=$(getenv_of XDG_SESSION_TYPE)
XDG_SESSION_ID=$(getenv_of XDG_SESSION_ID)
if [ -z "${XDG_SESSION_ID:-}" ]; then
    XDG_SESSION_ID=$(loginctl list-sessions --no-legend 2>/dev/null | awk -v u="$(id -u)" '$2==u && $4=="seat0"{print $1; exit}')
fi
if [ -z "${XDG_SESSION_TYPE:-}" ] && [ -n "${XDG_SESSION_ID:-}" ]; then
    # loginctl 的 Type 最权威
    XDG_SESSION_TYPE=$(loginctl show-session "$XDG_SESSION_ID" -p Type --value 2>/dev/null)
fi
case "${XDG_SESSION_TYPE:-}" in
    wayland|x11) ;;
    *) if is_wayland_session; then XDG_SESSION_TYPE=wayland
       elif [ -n "${DISPLAY:-}" ]; then XDG_SESSION_TYPE=x11
       else XDG_SESSION_TYPE=""; fi ;;
esac

export XDG_RUNTIME_DIR XDG_SESSION_TYPE
[ -n "${XDG_SESSION_ID:-}" ] && export XDG_SESSION_ID
[ -n "${WAYLAND_DISPLAY:-}" ] && export WAYLAND_DISPLAY
[ -n "${DISPLAY:-}" ] && export DISPLAY
[ -n "${XAUTHORITY:-}" ] && export XAUTHORITY
[ -n "${DBUS_SESSION_BUS_ADDRESS:-}" ] && export DBUS_SESSION_BUS_ADDRESS

if [ "${1:-}" = "--show" ]; then
    printf 'session process : %s (pid %s)\n' "$PROC" "$PID"
    printf 'session type    : %s\n' "${XDG_SESSION_TYPE:-未知}"
    printf 'wayland display : %s\n' "${WAYLAND_DISPLAY:-（无）}"
    printf 'x11 display     : %s%s\n' "${DISPLAY:-（无）}" "$(is_wayland_session && printf '（Xwayland，非 X11 会话）')"
    printf 'session id      : %s\n' "${XDG_SESSION_ID:-（未知）}"
    printf 'xdg runtime dir : %s\n' "${XDG_RUNTIME_DIR:-（无）}"
    printf 'dbus address    : %s\n' "${DBUS_SESSION_BUS_ADDRESS:-（无）}"
    exit 0
fi

for v in XDG_RUNTIME_DIR XDG_SESSION_TYPE XDG_SESSION_ID WAYLAND_DISPLAY DISPLAY XAUTHORITY DBUS_SESSION_BUS_ADDRESS; do
    eval "val=\${$v:-}"
    [ -n "$val" ] && printf 'export %s=%q\n' "$v" "$val"
done
exit 0
