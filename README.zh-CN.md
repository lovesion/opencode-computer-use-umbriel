[简体中文](README.zh-CN.md) · [English](README.md)

# opencode-computer-use-umbriel

面向 [Umbriel](https://github.com/noctalia-dev/umbriel) Wayland 合成器（wlroots）
上 AI agent 的 computer-use 技能。

一个让 LLM agent 直接操作 Umbriel 桌面的 agent skill：

- **watch** — 通过 `grim`（wlr-screencopy）截图，按输出拼接成一张完整布局画布；
  截图前先唤醒 DPMS 关闭的输出（否则 grim 会一直卡住）
- **find** — 从一行 `umbriel subscribe windows` 拿到完整窗口表（id / app_id /
  title / geometry / pid）
- **act** — 指针走 `cu-vp`：一个自包含的 `zwlr_virtual_pointer-unstable-v1` C
  客户端，在整个布局上做**绝对**移动，像素级落点，且完全不受指针加速影响
  （不同于 `ydotool` 的相对扫动）
- **type** — ASCII 走 `ydotool` keycode；中日韩/非 ASCII 走 `wl-copy` +
  `Ctrl+V`，并恢复原剪贴板
- **guard** — 会话锁定时拒绝注入输入（`loginctl` 的 `LockedHint`）

一切都使用**逻辑（布局）坐标**——和 `umbriel outputs` 报告的是同一个空间——所以
无论 HiDPI 缩放多少，截图像素只需一个 `scale` 系数就能映射到点击坐标。

这是 Umbriel/wlroots 版。KDE Plasma 6 版（spectacle + kdotool + KWin script 控制
窗口）在 [`lovesion/opencode-computer-use-kde`](https://github.com/lovesion/opencode-computer-use-kde)。

## 目录结构

```
opencode-computer-use-umbriel/
├── SKILL.md                # 给 agent 看的操作手册（放进 skill 目录，命名为 computer-use）
├── README.md               # 英文说明
├── README.zh-CN.md         # 本文件
├── LICENSE                 # MIT
└── scripts/
    ├── cu                  # `cu` 命令行（python3，标准库 + Pillow）
    ├── session-env.sh      # 为 agent shell 找回会话环境（它通常没有 DISPLAY/WAYLAND_DISPLAY）
    ├── calib.html          # 客观的点击坐标校准页
    └── src/                # cu-vp 源码：自行构建，不依赖 AUR
        ├── build.sh
        ├── cu-vp.c
        └── wlr-virtual-pointer-unstable-v1.xml   # 协议定义（MIT，© 2019 Josef Gajdusek）
```

## 安装

依赖：

```
umbriel             # wlroots 合成器（例如 CachyOS 的包）
grim                # wlr-screencopy 截图
ydotool (ydotoold)  # 键盘/输入；启用 ydotoold 用户服务，配好 /dev/uinput ACL 或 input 组
wl-clipboard        # wl-copy / wl-paste
python3 + pillow    # cu 运行时
gcc, wayland-scanner, wayland-client   # 构建 cu-vp
```

1. 构建虚拟指针助手（自包含，协议 XML 随仓库，不需要 wlr-protocols 包）：

```bash
cd scripts/src && sh build.sh      # → ../cu-vp
```

2. 把仓库复制到 agent 的 skill 目录：

```bash
cp -r opencode-computer-use-umbriel ~/.config/opencode/skills/computer-use
# Claude Code / Codex：
# cp -r opencode-computer-use-umbriel ~/.claude/skills/computer-use
```

技能从 `SKILL.md` 加载；agent 通过 `scripts/cu` 调用。

## 用法

```bash
CU=~/.config/opencode/skills/computer-use/scripts/cu

$CU env                          # 自检：会话变量 / 工具 / 锁屏状态 / 布局
$CU outputs [--json]             # 输出表：逻辑位置、尺寸、缩放、电源状态
$CU windows [regex] [--json]     # 窗口表：id / app_id / geometry / title（* = 活动）
$CU active                       # 活动窗口 JSON
$CU focus <regex> [--warp]       # 激活窗口（--warp 同时把指针移到窗口中心）
$CU close [regex]                # 关闭窗口
$CU launch <cmd...>              # 经合成器启动（带 activation token）
$CU pos                          # 指针位置（本工具最后一次设置的位置；见注意事项）

$CU shot                         # 全布局截图（1600px JPEG）+ 坐标映射
$CU shot --grid 100              # 叠加逻辑坐标网格（推荐）
$CU shot --crop X,Y,W,H --grid 50 # 局部 1:1 放大裁切
$CU shot --kind window           # 活动窗口 = 裁到它的矩形（这里点击也有效）
$CU at <meta.json> <ix> <iy>     # 图像像素 → 逻辑坐标
$CU imgclick <meta.json> <ix> <iy> # 在图像像素处点击（自动映射）

$CU move X Y                     # 绝对指针定位（0–1px）
$CU click [X Y] [--button r|m|l] [--repeat 2]
$CU drag X1 Y1 X2 Y2
$CU scroll [N] [--direction up|down] [--horizontal]
$CU type "text"                  # ASCII 走 ydotool；中文走剪贴板 + Ctrl+V
$CU key ctrl+shift+t             # 组合键（键名见 cu 里的 KEYMAP）
$CU clip / $CU clip --set "text" # 读取 / 写入剪贴板
$CU msg '<action> ...'           # 逃生口 → umbriel msg（dpms、移动窗口、工作区……）
```

### 典型的 agent 循环

1. `$CU shot --grid 100`（或对已知窗口 `--crop` 1:1）——不要从缩小的截图里猜坐标。
2. 优先用 `$CU windows <regex>` 拿窗口几何作为基准，再用网格微调。
3. `$CU focus <regex>` 激活（可选 `--warp`）。
4. 输入/点击前用 `$CU active` 确认焦点。
5. `$CU click / type / key / drag`。
6. 重新截图验证；能客观验证（文件、剪贴板）就优先客观验证。

## 为什么这样设计

- Wayland 没有全局输入注入。wlroots 合成器导出 `zwlr_virtual_pointer_v1`，它
  （不同于 uinput）允许客户端指定整个布局上的**绝对**落点，不受指针加速影响——
  这就是 `cu-vp`。
- 键盘留在 uinput（`ydotool`）上：虚拟**键盘**没有加速问题，`ydotool type/key`
  也能覆盖组合键和终端输入。
- 多输出截图按输出（`grim -o`）拍摄，再按每个输出的逻辑原点 × 缩放拼到同一张画布，
  所以即使 HiDPI，图像像素也能线性映射到布局坐标。
- agent shell 通常没有 `DISPLAY`/`WAYLAND_DISPLAY`；`session-env.sh` 从合成器/壳
  进程（`noctalia`/`umbriel`/……）找回真实会话环境。

## 实测精度（2026-12-02，Umbriel 0.1.0.r1737，单 eDP-1 2560x1600 @ scale 1.0）

用 `scripts/calib.html` 验证（页面会把每次点击的 `clientX/clientY` 写进自己的窗口
标题）：

| 项目 | 结果 |
| --- | --- |
| `cu-vp abs` → 应用收到的坐标 | (300,250) 和 (800,650)，**0px 误差** |
| `imgclick`（1:1 全屏截图） | 0px |
| `imgclick`（缩到 1280 宽，scale=2.0） | 0px |
| `--kind window` 裁切 + 点击 | 0px |
| `drag` 1412,832 → 1612,1032 | 应用收到 500,300 → 700,500（0px） |
| `scroll` 上滚 ×5 | 终端视口移动 |
| `type` 中文 + Enter + ctrl+c | 屏幕内容一致 |
| 输出 DPMS 关闭时 grim | 自动 `umbriel msg dpms-on` 后截图成功（否则永久阻塞） |

**结论：绝对输入链路是像素级准确的；剩余误差来自人眼看截图。** 始终用 `--grid` 或
1:1 `--crop`。

## 已知坑

1. **无法读取指针位置**：Wayland 没有“查询光标”协议，Umbriel CLI 也不提供。
   `cu pos` 返回的是**本工具**最后一次设置的位置（`~/.local/state/cu/pointer.json`）。
   如果人动过鼠标，先用 `cu move X Y` 重新对齐。
2. **`cu-vp` 需要合成器支持 `zwlr_virtual_pointer_manager_v1`**（Umbriel 有）。不支持
   的合成器上，`cu` 会退回 ydotool 相对移动（受加速影响，**不准确**）。重新构建：
   `scripts/src/build.sh`。
3. **绝对坐标是布局坐标**：`cu-vp abs X Y W H` 接收整个布局尺寸，由 `cu` 从
   `umbriel outputs` 推导。单输出已验证；多输出 + 混合缩放尚未验证。
4. **输出 DPMS 关闭时 grim 会卡住**：`cu shot` 会先跑 `umbriel msg dpms-on`（副作用：
   **把屏幕点亮**——无人值守运行时注意）。
5. **拖拽必须在同一个连接内完成**：每次 `cu-vp` 调用都会新建虚拟指针设备，按下和
   抬起之间换进程会丢失按键状态。所以 `cu drag` 使用单进程的 `cu-vp drag` 子命令。
6. **`umbriel subscribe windows` 是流式的**：`cu` 读第一行后杀掉它。不要把
   `umbriel subscribe windows | head -1` 放进 shell 的 `$( )` 里——会阻塞。用
   `umbriel windows`（给人看）或 `cu windows --json`（id/几何）。
7. **`umbriel windows` 不带窗口 id**；`umbriel subscribe windows` 的 JSON 才有
   32 位十六进制 id。
8. **肉眼误差**仍是最大的坐标误差来源（1600 宽的截图里 100 逻辑像素约等于 62 图像
   像素）。用 `--grid` 或 1:1 `--crop`。
9. **会捕获指针的表面**（游戏、Looking Glass、远程桌面）会在内部把指针扭走——改移动
   窗口，或走键盘路径。
10. **非 ASCII**：ydotool 发的是 keycode，所以中日韩走 `wl-copy` + `Ctrl+V`，并恢复
    原剪贴板；禁止粘贴的密码框需要逐字符 `key`。
11. **锁屏检查**依赖 `loginctl LockedHint`（noctalia 锁屏时设置）。DPMS 关闭**不是**
    锁屏：输入仍然有效，而且会把屏幕唤醒。

## 校准 / 回归

不要在用户正在用的窗口上测试：

```bash
CU=scripts/cu   # 仓库：/path/to/opencode-computer-use-umbriel/scripts/cu
eval "$( scripts/session-env.sh )"
setsid google-chrome --user-data-dir=/tmp/cu-prof --no-first-run \
    --no-default-browser-check --app=file://$PWD/scripts/calib.html \
    --window-size=900,700 &

# 页面把 mousedown/mouseup 的 clientX/Y 写进窗口标题，再读回来：
$CU windows calib
$CU move <winx+expectedx> <winy+expectedy> && $CU click
```

## 许可

MIT。随仓库的 `wlr-virtual-pointer-unstable-v1.xml` 版权归 © 2019 Josef Gajdusek，
MIT（文件内保留署名）。除特别注明外，`cu`、`cu-vp.c`、`session-env.sh` 和
`calib.html` 均为原创。
