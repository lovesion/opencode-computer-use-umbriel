---
name: Computer use (Umbriel Wayland)
description: 让 agent 看屏幕、找窗口、移动鼠标、敲键盘、点击、拖拽，直接在 Umbriel（wlroots 合成器）Wayland 会话上操作 GUI。用户说 帮我看下屏幕 / 帮我点 / 帮我输入 / 操作某个程序 / 截图看看 / computer use 时使用。基于 grim + umbriel(窗口/布局) + cu-vp(zwlr_virtual_pointer 绝对坐标) + ydotool，不依赖 KDE/KWin。
---

# Skill: Computer use (Umbriel / wlroots Wayland)

# Computer use（Umbriel · wlroots · Wayland）

| 能力 | 实现 | 说明 |
| --- | --- | --- |
| 看 | `grim`（wlr-screencopy） | 逐输出截图后拼成整屏画布；断电时先 `dpms-on` 再截 |
| 找 | `umbriel subscribe windows` | 一次拿到全部窗口的 id / app_id / 标题 / 几何（JSON） |
| 动 | `cu-vp`（`zwlr_virtual_pointer`） | **绝对坐标**注入指针，不受指针加速影响 |
| 打 | `ydotool`（`/dev/uinput`） | 键盘输入/组合键；中文走剪贴板 + `Ctrl+V` |
| 卫 | `loginctl` `LockedHint` | 锁屏时拒绝注入（noctalia 锁屏会 SetLockedHint） |

这套是 2026-12 从 KDE 版迁过来的：KDE 版用 `kdotool`（KWin 脚本 DBus）找窗口、
`spectacle` 截图、`qdbus org.freedesktop.ScreenSaver` 查锁屏，在 Umbriel 上全部不可用。
现在 `kdotool`/`spectacle`/KWin 脚本/QDBus 都不再需要。

为什么这样分工：Wayland 没有全局注入 API。Umbriel 导出 `zwlr_virtual_pointer_v1`，
用它可以直接指定「落点是哪一逻辑像素」；键盘仍交给 uinput（`ydotoold` 以 user service 常驻）。

## 命令

```bash
CU=~/.config/opencode/skills/computer-use/scripts/cu

$CU env                          # 自检：会话变量 / 工具 / 锁屏状态 / 布局
$CU outputs [--json]             # 输出表：逻辑位置、尺寸、缩放、电源
$CU windows [正则] [--json]       # 窗口表：id / app_id / 几何 / 标题（* = 活动）
$CU active                       # 活动窗口 JSON
$CU focus <正则> [--warp]         # 激活窗口（--warp 顺带把指针移到窗口中心）
$CU close [正则]                  # 关窗口
$CU launch <cmd...>              # 用合成器启动（umbriel msg spawn，带激活 token）
$CU pos                          # 指针位置（本工具最后一次落点，见坑 1）

$CU shot                         # 整屏截图（1600 宽 JPEG）+ 坐标映射
$CU shot --grid 100              # 叠加逻辑坐标网格（强烈推荐，见"目测误差"）
$CU shot --crop X,Y,W,H --grid 50 # 局部 1:1，最好用
$CU shot --kind window            # 活动窗口 = 按窗口矩形裁剪（点击同样可用）
$CU at <meta.json> <ix> <iy>      # 截图像素 → 逻辑坐标
$CU imgclick <meta.json> <ix> <iy> # 按截图像素直接点击（自动换算）

$CU move X Y                     # 绝对定位（0–1px）
$CU click [X Y] [--button r|m|l] [--repeat 2]
$CU drag X1 Y1 X2 Y2
$CU scroll [N] [--direction up|down] [--horizontal]
$CU type "文本"                   # ASCII 敲键；含中文自动走剪贴板 + Ctrl+V 并恢复原剪贴板
$CU key ctrl+shift+t             # 组合键（键名见脚本 KEYMAP）
$CU clip / $CU clip --set "文本"  # 读/写剪贴板
$CU msg '<action> ...'            # 逃生口：原样转给 `umbriel msg`（dpms-on、窗口移动、workspace…）
```

## 标准动作循环

1. `$CU shot --grid 100`，或在已知窗口上 `--crop`（1:1）——**不要**凭普通缩放图猜坐标。
2. 定位目标：优先 `$CU windows <正则>` 拿窗口几何做基准，再叠加网格微调。
3. `$CU focus <正则>` 激活（必要时 `--warp`）。
4. **输入前校验焦点**：`$CU active` 必须是目标窗口，否则停。
5. `$CU click / type / key / drag`。
6. 截图复查。能落盘的（编辑器、终端）优先用文件/剪贴板做客观验证。

脚本在 `move/click/drag/type/key` 前会检查锁屏（`loginctl` `LockedHint`），锁着直接中止，
避免把输入打进密码框。

## 实测精度（2026-12-02，umbriel 0.1.0.r1737，单屏 eDP-1 2560x1600 @ scale 1.0）

用 `scripts/calib.html`（chrome `--app` 打开，页面把自己的点击坐标写进窗口标题）做客观对照：

| 项 | 结果 |
| --- | --- |
| `cu-vp abs` → 应用收到坐标 | **(300,250) 与 (800,650) 均为 0px 误差** |
| `imgclick`（整屏 1:1 截图） | 0px |
| `imgclick`（整屏缩到 1280 宽，scale=2.0） | 0px（800,400 → 逻辑 1600,800） |
| `--kind window` 裁剪截图 + 点击 | 0px |
| `drag` 1412,832 → 1612,1032 | 应用收到 500,300 → 700,500（0px） |
| `scroll` up×5 | 终端视口从 39–60 行移到 24–48 行 |
| `type` 中文 + `Enter` + `ctrl+c` | 输入内容与显示完全一致 |
| `grim` 断电时 | 自动 `umbriel msg dpms-on` 后正常出图（否则一直卡住） |

**结论：绝对注入链路像素级准确，剩下的误差全来自"我目测截图估坐标"。**
所以流程里一定要用 `--grid`（直接读逻辑坐标标签）或 `--crop` 1:1。

## 标定/回归方法

改完工具想验证时，不要拿用户正在用的窗口试验：

```bash
CU=scripts/cu   # repo 内：$/path/to/opencode-computer-use-umbriel/scripts/cu
eval "$( scripts/session-env.sh )"
setsid google-chrome --user-data-dir=/tmp/cu-prof --no-first-run \
    --no-default-browser-check --app=file://$PWD/scripts/calib.html \
    --window-size=900,700 &

# 页面把 mousedown/mouseup 的 clientX/Y 写进窗口标题，用 cu 读回做对照
$CU windows calib                       # 拿窗口几何 + 标题里的实际坐标
$CU move <窗口x+预期x> <窗口y+预期y> && $CU click
```

## 已知坑

1. **读不到指针位置**：Wayland 没有"查询光标坐标"的协议，Umbriel 的 CLI 也不提供。
   `cu pos` 返回的是**本工具最后一次落点**（`~/.local/state/cu/pointer.json`）。
   如果用户自己动了鼠标，先 `cu move X Y` 重新对齐，别信旧值。
2. **`cu-vp` 依赖合成器导出 `zwlr_virtual_pointer_manager_v1`**：Umbriel 有。
   换到不导出它的合成器时脚本会退化成 `ydotool` 相对位移（有指针加速，**不准**）。
   重新编译：`scripts/src/build.sh`（需要 `gcc` + `wayland-scanner` + `wayland-client`；
   协议 XML 已随包带在 `scripts/src/`，不需要 wlr-protocols）。
3. **绝对坐标是布局坐标**：`cu-vp abs X Y W H` 的 `W H` 传的是整个布局尺寸
   （`cu` 自动从 `umbriel outputs` 取）。单输出已验证；多输出 + 混合缩放未验证。
4. **`grim` 在输出断电时会无限期卡住**：`cu shot` 会先 `umbriel msg dpms-on` 再截图
   （副作用：**会把屏幕点亮**，无人值守时注意）。
5. **拖拽必须在同一个连接里做完**：每次 `cu-vp` 调用会新建一个虚拟指针设备，
   中途换进程会结束按住状态（拖不动）。所以 `cu drag` 走的是 `cu-vp drag` 单进程版本。
6. **`umbriel subscribe windows` 是流式输出**：`cu` 读第一行后就 kill。
   别在 shell 里写 `umbriel subscribe windows | head -1` 放进 `$( )` —— 会挂住。
   要列表用 `umbriel windows`（人看）或 `cu windows --json`（带 id/几何）。
7. **`umbriel windows` 不带窗口 id**，`umbriel subscribe windows` 的 JSON 才有（32 位 hex）。
8. **`spectacle`/`kdotool` 规则全部作废**：窗口激活是 `umbriel msg window-focus <id>`，
   移动/缩放是 `window-move-to` / `window-move-by` / `window-clear-region` 等（见 `umbriel msg --help`）。
9. **目测误差**（仍是最大的误差源）：整屏缩放图里 100px 逻辑 ≈ 62 图像像素（1600 宽时）。
   用 `--grid` 或 `--crop` 1:1。
10. **抢指针的窗口**：游戏、Looking Glass、远程桌面会捕获指针并在内部 warp，
    在它们上面点击不可靠 —— 挪开窗口，或改用键盘路径。
11. **非 ASCII**：ydotool 按 keycode 敲键打不了中文 → 自动 `wl-copy` + `Ctrl+V` 并恢复原剪贴板；
    目标禁用粘贴时（密码框）改用 `key` 逐键。
12. **锁屏检测**依赖 `loginctl` 的 `LockedHint`（noctalia 锁屏会 SetLockedHint）。
    屏幕断电（DPMS off）**不算锁屏**，注入仍会生效并唤醒屏幕。

## 依赖

- `umbriel`（CachyOS 源，`wlroots` 系合成器）：`windows`/`outputs`/`subscribe`/`msg` 全部来自它。
- `cu-vp`：本仓库自带源码，`scripts/src/build.sh` 编译到 `scripts/cu-vp`。
- `grim`（`wlr-screencopy`）、`ydotool` + `ydotoold`（user service，`/dev/uinput` 已授 ACL）
- `wl-clipboard`、`python3` + `PIL`、`loginctl`（systemd）
- 不需要：`kdotool`、`spectacle`、`qdbus6`、`KDE_SESSION_VERSION`

## 未验证

- 多输出 / 混合缩放下的绝对坐标映射（当前布局只有 eDP-1 @1.0）。
- `scroll` 的精确一格像素量（只验证了"确实滚动了"）。
- 锁屏 guard 的**触发**路径（无人值守时不敢主动锁屏测试，只验证了未锁时正常放行）。
