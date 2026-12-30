---
AIGC:
    Label: "1"
    ContentProducer: 001191440300708461136T1XGW3
    ProduceID: 67ecc5f9027937a2f9d24dfa6fa9da42_cffb4d0e040011f2b8f452540038ca45
    ReservedCode1: jvAMIaDLREMMkWvbQgqL1Y5WBig4onfNjSm2ruAAKtxE5AgVEiGieZoKgswZAkhRkA0WB7bYGwc07/S6ITGeTl7ho3LzgbEVDGzNs4VfRAAKT55S7fN3J9G+gEPdG8DKa/UxRTGn+sDMrRgnmQSnzj9/desh6TKeXcw4k82bpr5qBC10ex+wkkCBpJ4=
    ContentPropagator: 001191440300708461136T1XGW3
    PropagateID: 67ecc5f9027937a2f9d24dfa6fa9da42_cffb4d0e040011f2b8f452540038ca45
    ReservedCode2: jvAMIaDLREMMkWvbQgqL1Y5WBig4onfNjSm2ruAAKtxE5AgVEiGieZoKgswZAkhRkA0WB7bYGwc07/S6ITGeTl7ho3LzgbEVDGzNs4VfRAAKT55S7fN3J9G+gEPdG8DKa/UxRTGn+sDMrRgnmQSnzj9/desh6TKeXcw4k82bpr5qBC10ex+wkkCBpJ4=
---

# DemonStar 跨平台移植方案

> 基于 `disp06/ps-vita-recomp-demonstar`（v1.05，2026-12-15）源码实测分析
> 编写日期：2026-12-30

---

## 0. 结论先行

**这个项目离"跨平台"只差一个 host 层。** 游戏逻辑已经通过 x86→C 静态重编译变成平台无关的纯 C，Win32/DirectX 被重写成约 20 个 .c 文件的自研运行时，所有平台差异被收敛在 `rt/host.h` 的 **11 个函数 + 1 个输入结构体**里。

因此：

| 事项 | 判断 |
|---|---|
| 是否需要改重编译产物 `gen/*.c` | 不需要（几百 MB 的机械翻译代码，与平台无关） |
| 是否需要改 Win32 运行时 `rt/*.c` | 基本不需要（ddraw/dsound/kernel32 只通过 host.h 出海） |
| 移植实际工作量 | = 新写一个 `host_xxx.c`（400~900 行）+ 一个构建脚本 |
| 桌面三平台（Win/Linux/macOS） | 一套 SDL2 host 全覆盖，1~2 人日 |
| Android | 在 SDL2 host 基础上加 Gradle/NDK + 触控，4~7 人日 + 真机调优 |
| 最大硬约束 | 必须自备原版 `ds.exe`，且 MD5 必须匹配，否则重编译出的 C 代码与运行时校验对不上 |

---

## 1. 法律与分发边界（先明确，避免踩坑）

| 项 | 说明 |
|---|---|
| 技术性质 | 静态重编译（AOT 二进制翻译），不是模拟器、不是源码反编译；生成的是把原始 x86 指令逐函数翻译出的 C 代码 |
| 游戏本体 | 仓库**不含**游戏文件。`games/ds1`、`games/sm1` 只有 `.keep` 占位 |
| 可分发内容 | 只能分发 host 层代码、构建脚本、运行时替换代码；**不得**分发 `ds.exe`、`*.glb`、音色库以外的商业素材 |
| 第三方组件 | TinySoundFont（MIT）；GeneralUser GS 音色库另带许可，打包时须随包附带 `LICENSES.txt` |

原版文件指纹（来自仓库 README，仅这两个 MD5 版本能通过运行时校验）：

| 游戏 | 文件 | MD5 |
|---|---|---|
| DemonStar（1998, Win95） | `PROGRAM/ds.exe` | `a84f0408db9e46204226688f71e10b70` |
| DemonStar: Secret Missions 1（2002） | `ds.exe` | `1fc3b043f0c881062ced47a64bf92737` |

额外资源文件清单（来自 `Makefile.vita` 的 `GAME_FILES`）：

- ds1：`ds.exe`、`Game.glb`、`Game2.glb`
- sm1：`ds.exe`、`Game.glb`、`GAME2.glb`、`Game3.glb`、`game1.glb`、`demon1.ifr`、`player1.bmp`、`player2.bmp`

> 注意 sm1 的文件名大小写不统一（`Game.glb` / `GAME2.glb` 并存），而 `kernel32.c` 走的是 `host_game_dir()` + fopen 路径查找，Windows 上不区分大小写、Linux/Android 上区分。**跨平台时这里必须做一次大小写不敏感的路径兜底**，否则 SM1 会在 Linux 上找不到资源。这是现有代码里最容易踩的第一个坑。

---

## 2. 代码分层与数据流

```
ds.exe (x86 PE, 1998)
   │  tools/pe.py        递归下降 + 数据段代码指针 + 空洞填充 + MSVC switch 表 → 找出全部函数
   │  tools/recomp.py    每个函数翻译成一个 C 函数，寄存器=局部变量，标志位惰性求值，
   │                     x87 用 double 模拟，导入表变成对运行时的直接调用，间接调用走分派表
   ▼
gen/ds1_code*.c + gen/ds1_tables.c   (平台无关)
gen/stubs.c / gen/*_shims.txt        (由 gen_stubs.py 生成)
   │
   ├── rt/rt_core.c        guest 内存池（64MB MEM）+ 寄存器上下文 + FPU 状态
   ├── rt/kernel32.c       文件、注册表、堆、时间 → host_game_dir()/host_save_dir()
   ├── rt/user32.c        窗口、消息、键盘状态
   ├── rt/gdi32.c         字体、位图
   ├── rt/ddraw.c          8bpp 调色板表面 → flip 时调 host_present(pix,w,h,pitch,pal)
   ├── rt/dsound.c        软件混音，音频线程拉 audio_mix(out, frames)
   ├── rt/dinput.c         键盘/手柄状态
   ├── rt/winmm.c          MIDI 播放 → synth_tsf.c（TinySoundFont）
   ├── rt/netplay.c        双人锁步联机，rt_poll_input → host_poll()
   └── rt/main.c           入口：分配 guest 内存、LoadPE、rt_init、跳进游戏 entry
   │
   ▼
rt/host.h  ← 唯一平台边界
   ├── rt/host_vita.c      PS Vita（sceDisplay / SceAudio / SceCtrl）
   └── rt/host_linux.c     现状：headless 自动化测试host（脚本输入 + 帧导出 + WAV 录制 + UDP 联机），无窗口
```

关键点：仓库里已有的 `host_linux.c` **不是**给玩家用的 Linux 版，它是给 CI 和联机对拍用的无窗口测试宿主。真正对外的"跨平台版"需要新写。

---

## 3. 移植契约：host 层接口清单

全部声明在 `rt/host.h`，新平台只要把这几个符号填满，就能链接出完整游戏。

### 3.1 必须实现

| 接口 | 语义 | 实现要点 |
|---|---|---|
| `void host_vlog(const char *fmt, va_list)` | 日志输出 | 落文件 + stderr；Vita 版写 `ux0:data/DemonStar/log.txt` |
| `void host_fatal(const char *msg)` | 致命错误，带 `noreturn` | 弹消息框（桌面）/ 打日志后 abort |
| `uint32_t host_ticks_ms(void)` | 毫秒单调时钟 | 必须单调，直接决定游戏速度与联机锁步 |
| `uint64_t host_ticks_us(void)` | 微秒单调时钟 | `rt_us/rt_ms/rt_advance_us` 的底层 |
| `void host_sleep_ms(uint32_t)` | 睡眠 | 帧率节流用 |
| `const char *host_game_dir(void)` | 游戏资源目录 | 只读；`kernel32.c` 会拼 `newstuff` 子目录 |
| `const char *host_save_dir(void)` | 存档目录 | 可写，不存在要创建 |
| `void host_video_init(int w, int h)` | 视频初始化 | 建窗口/上下文，只在尺寸变化时重建 |
| `void host_present(const uint8_t *pix, int w, int h, int pitch, const uint32_t *pal)` | **核心**：提交一帧 8bpp 索引帧 + 256 项调色板（`0x00RRGGBB`） | 需自己做调色板展开、缩放、呈现 |
| `void host_audio_init(void)` | 音频初始化 | 起独立线程或开设备回调 |
| `void host_audio_lock/unlock(void)` | 混音缓冲互斥 | mutex；`audio_mix()` 由运行时实现，host 只负责拉 |
| `void host_poll(host_input_t *in)` | 输入轮询，每帧一次 | 填 `HB_*` 位掩码 + 双人 |

`host_input_t` 结构体（已在 host.h 定死，跨平台不要改）：

```c
typedef struct {
    uint32_t buttons;   /* HB_UP/DOWN/LEFT/RIGHT/FIRE/BOMB/START/SELECT/L/R/TRIANGLE/SQUARE */
    int ax, ay;         /* 左摇杆 -128..127 */
    int quit;           /* 置 1 让游戏退出 */
    int touch, tx, ty;  /* 触摸（当前未使用，Android 可启用） */
    int p2_present;     /* 第二手柄在位 */
    uint32_t buttons2;
    int ax2, ay2;
} host_input_t;
```

### 3.2 可选实现（不实现则有降级路径）

| 接口 | 用途 | 缺失后果 |
|---|---|---|
| `const char *host_soundfont_path(void)` | 返回 `GeneralUser-GS.sf2` 路径（`synth_tsf.c` 调用） | 链接 `rt/synth_null.c` 即可，游戏静音但可玩 |
| `int host_net_send(const void*, int)` / `int host_net_recv(void*, int)` | 双人锁步联机，UDP | 无联机，单机功能不受影响 |

音频规格固定：**44100 Hz、立体声、s16**（`HOST_AUDIO_RATE`），host 侧拉帧。

---

## 4. 关键实现难点与处理方案

### 4.1 8bpp 调色板呈现（工作量的 60%）

`pal` 是 256 项 `0x00RRGGBB`，需要展开成 32 位再上屏。两种做法：

- **推荐（简单可靠）**：`SDL_PIXELFORMAT_ARGB8888` + `SDL_TEXTUREACCESS_STREAMING`，每帧在 host 侧做 `dst[x] = 0xFF000000u | pal[src[x]]`，再 `SDL_UpdateTexture`。
- **更快（Android 低端芯片）**：预先把 256 色调色板展开成查找表（`uint32_t lut[256]`，调色板变了才重建），逐像素查表；逐行处理时注意 `pitch` 而非 `w*1` 作为源行跨度。

缩放策略沿用 Vita 的三档（启动器里可选），桌面建议映射成：原像素 1:1（整数倍）、4:3 拉伸、铺满窗口。

### 4.2 音频线程模型

不要在主线程里同步混音。正确顺序：

1. `host_audio_init()` 打开音频设备（SDL2：`SDL_OpenAudioDevice` + `SDL_QueueAudio`，或直接给 callback）。
2. 混音在线程/回调里跑：`host_audio_lock(); audio_mix(buf, frames); host_audio_unlock();`
3. 锁只保护混音缓冲；**不要**在锁内做设备 I/O，否则 Android 上会掉帧爆音。

### 4.3 输入映射要重新设计（不能照抄 Vita 表）

Vita 版为了手柄按键稀缺，把 `HB_TRIANGLE` 映射成 Enter、`HB_SELECT` 映射成 Esc、`HB_START` 映射成 F2。桌面/安卓有真实键盘或足够按键，应当重新映射：

| 功能 | 桌面建议 | 手柄 |
|---|---|---|
| 移动 | 方向键 / WASD | 左摇杆 / 十字键 |
| 开火 | Z / 空格 | A（南键） |
| 大招 | X | B（东键） |
| 开始 / 暂停 | Enter | START |
| 菜单 / 返回 | Esc | BACK |
| 姓名输入 | L+方向键 / R 确认 | LB+方向键 / RB |

双人同屏（`buttons2`）建议做成：同一份输入集，手柄 2 或键盘右侧键位区。

### 4.4 时基与帧率

`host_ticks_ms/us` 直接喂给游戏内部的 `rt_advance_us`，是游戏判定"现在几点"的唯一来源，也是联机锁步的前提。三平台都要求：

- 用单调时钟（`clock_gettime(CLOCK_MONOTONIC)` / `QueryPerformanceCounter` / `clock_gettime` on Android）。
- **不要**用墙钟，系统改时间会导致游戏卡死或双人失步。

### 4.5 存档与资源路径

| 平台 | `host_game_dir()` | `host_save_dir()` |
|---|---|---|
| Linux | `./demonstar`（或可执行文件同级 `data/`） | `$XDG_DATA_HOME/demonstar` 或 `~/.local/share/demonstar` |
| Windows | exe 同级 `data\` | `%APPDATA%\DemonStar\save` |
| macOS | `.app/Contents/Resources/data` | `~/Library/Application Support/DemonStar` |
| Android | 首次启动从 assets 解压到 `filesDir/game` | `filesDir/save` |

Android 上 `kernel32.c` 用的是标准 fopen，所以资源**必须先解压出 assets**，不能直接按 assets 路径 fopen。

### 4.6 32 位 guest 与宿主的边界

guest 内存是一块显式分配的 64MB 池（`GUEST_MEM_SIZE = 0x4000000`），游戏内部指针全是 32 位偏移。host 层收到的 `pix` 已经是宿主可直接读取的线性缓冲，但：

- 严禁在 host 层把 guest 的 32 位"指针值"强转成宿主 `void*`（ARM64/Windows x64 都会崩）。
- `host_present` 的 `pitch` 可能大于 `w`（表面填充对齐），必须按行拷贝。

### 4.7 编译器标志别丢

现有构建固定使用 `-fno-strict-aliasing -fwrapv`。重编译产物存在大量"依赖内存别名"和"有符号溢出回绕"的代码，去掉这两个标志在 GCC 12 / Clang 16 上会随机出错误逻辑，尤其在 `-O2` 以上。Android NDK 同理。

### 4.8 性能画像（Android 需要重点关注）

重编译产物本质是"把 x86 指令逐条翻译成 C"，没有做指令级优化，单核占用高。Vita（ARM Cortex-A9 444MHz 级别）能跑，说明预算宽松，但 Android 上仍建议：

- 关掉不必要的 per-frame 日志与 trace（`rt_trace`）。
- SDL 音频线程不要和主循环抢核（Android 上绑小核或让系统调度）。
- 不要盲目开 LTO：`gen/*_code*.c` 体量大，LTO 会让链接时间指数上升。

---

## 5. 分平台实施路线

### 5.1 P0：桌面 SDL2 host（Windows / Linux / macOS 一套代码）

**新增文件**

| 文件 | 内容 |
|---|---|
| `rt/host_sdl.c` | 全部 host.h 接口的 SDL2 实现（预计 600~800 行） |
| `rt/host_sdl_net.c`（可选） | BSD socket 版 `host_net_send/recv` |
| `Makefile.sdl` 或 `CMakeLists.txt` | 跨三平台构建 |
| `data/` 目录约定 | 放游戏文件与 sf2 |

**核心结构（骨架示意）**

```c
/* 视频 */
static SDL_Window *win; static SDL_Renderer *ren; static SDL_Texture *tex;
static int tex_w, tex_h; static uint32_t lut[256]; static uint32_t last_pal_key;
static uint32_t *rgba;

void host_video_init(int w, int h) { /* SDL_Init(SDL_INIT_VIDEO|AUDIO|GAMECONTROLLER) ... */ }

void host_present(const uint8_t *pix, int w, int h, int pitch, const uint32_t *pal) {
    /* 1) 调色板变没变？变了重建 lut[i] = 0xFF000000u | pal[i]  */
    /* 2) 逐行 src = pix + y*pitch; dst = rgba + y*w; dst[x] = lut[src[x]] */
    /* 3) SDL_UpdateTexture / SDL_RenderCopy / SDL_RenderPresent */
}

/* 音频：开设备 → 独立线程拉 audio_mix */
static void audio_thread(void *p) {
    int16_t buf[1024 * 2];
    while (running) {
        host_audio_lock(); audio_mix(buf, 1024); host_audio_unlock();
        SDL_QueueAudio(dev, buf, sizeof buf);
        SDL_Delay(5);            /* 队列水位控制 */
    }
}

void host_poll(host_input_t *in) { /* SDL_PollEvent + 键盘状态 + SDL_GameController */ }
```

**验证方式**：先跑 headless 版本录一段输入脚本与帧导出，再跑 SDL 版喂同一脚本，逐帧比对 `host_present` 的输入一致性（不需要人工看画面）。

**工作量**：1~2 人日（含调试）。

### 5.2 P1：Android

在 P0 的 host_sdl.c 上做分支，主要增量：

| 项 | 做法 |
|---|---|
| 构建 | SDL2 官方 `SDL2-<ver>` + `android-project` 模板，NDK r26+，Gradle 8；`build.sh android` 输出 APK |
| 资源 | 首次启动把 `assets/game/*` 解压到 `filesDir/game`，`host_game_dir()` 指向它 |
| 存档 | `filesDir/save`，`host_save_dir()` |
| 输入 | 触屏虚拟摇杆 + 开火/大招按钮 + 手势映射 START/SELECT；同时保留蓝牙手柄（SDL_GameController） |
| 显示 | 8bpp→RGBA 用 NEON 优化的调色板查表；窗口铺满 + 三档缩放选择 |
| 音频 | SDL2 audio（底层自动走 AAudio/OpenSL ES），44.1kHz 立体声 |
| 生命周期 | onPause 时提示走游戏内"保存并退出"（重编译游戏无 savestate，不能暴力杀进程保存） |

**主要风险**：触控手感和缩放比例需要真机反复调；NDK 版本与 SDL2 版本匹配；`gen/*.c` 在 Clang 下的警告量与编译时间。

**工作量**：4~7 人日。

### 5.3 P2 及以后可选目标

| 目标 | 增量 | 优先级 |
|---|---|---|
| ARM Linux 掌机（RG35XX / TrimUI 类） | 仓库已有 `Makefile.armlinux` 雏形（arm-linux-gnueabihf + static），仍需补一个带 fbdev/DRM + ALSA 的 host | 中 |
| macOS 原生打包 | SDL2 host 直接复用，只加 .app 打包 + 签名 + 沙盒存档路径 | 低 |
| WASM / Emscripten | 需处理 64MB 内存上限、pthread、MEMFS 资源挂载、音频中断回调 | 低（可行性未验证） |
| 双人联机（跨平台互通） | `netplay.c` 已实现延迟锁步 + 校验和检测，只需 host 层补 UDP 收发的平台实现（桌面对 Vita 理论上可互通，需实测） | 中 |

---

## 6. 构建与自验证流程

### 6.1 依赖

```bash
# 重编译链（必须）
python3 -m pip install pefile capstone

# 桌面构建
gcc / clang >= 12
pkg-config + sdl2 开发包

# 音色库（音乐）
tools/fetch_soundfont.sh    # 拉 GeneralUser GS 的 .sf2
```

### 6.2 步骤

```bash
# 1) 放好原版文件
cp /path/to/DemonStar/PROGRAM/{ds.exe,Game.glb,Game2.glb} games/ds1/
cp /path/to/DemonStarSM1/{ds.exe,Game.glb,game1.glb,GAME2.glb,Game3.glb,demon1.ifr,player1.bmp,player2.bmp} games/sm1/

# 2) 重编译（不依赖图形环境，纯 CPU 工作）
python3 tools/recomp.py games/ds1/ds.exe ds1 gen
python3 tools/recomp.py games/sm1/ds.exe sm1 gen
python3 tools/gen_stubs.py gen/ds1_shims.txt gen/sm1_shims.txt

# 3) 无窗口冒烟测试
./build.sh linux
DS_GAME=ds1 DS_MAXTIME=20000 DS_DUMP_MS=1000 DS_FRAMES=./frames ./build/demonstar

# 4) 桌面窗口版（新增后）
./build.sh sdl
```

`host_linux.c` 现成的调试开关（写测试用例时直接可用）：

| 环境变量 | 作用 |
|---|---|
| `DS_GAME=ds1|sm1` | 选游戏 |
| `DS_INPUT` / `DS_INPUT2` | 输入脚本文件（`时间ms 按键位掩码` 每行） |
| `DS_FRAMES` / `DS_DUMP_MS` | 帧导出目录 / 导出间隔 |
| `DS_MAXTIME` | 到时自动退出（毫秒） |
| `DS_BOT` 及 `DS_BOT_*` | 自动演示挂机（含过菜单、打字、放炸弹） |
| `DS_WAV` | 录一段混音结果做对拍 |
| `DS_SF2` | 指定音色库路径 |
| `DS_NET=host:7777` / `join:7777` | 本机双进程联机对拍 |
| `DS_TRACE` | 打开运行时逐指令 trace |

### 6.3 验收标准（建议写进 CI）

1. **行为不变量**：同一输入脚本下，headless 版与 SDL 版导出的帧内容哈希一致 → 证明新 host 没有改变游戏逻辑。
2. **联机一致性**：两个进程用 `DS_NET` 跑 8 分钟，校验和零失步。
3. **稳定性**：连续跑 30 分钟无内存增长（guest 池固定，主要看 host 侧泄漏）。
4. **音频**：`DS_WAV` 输出与 Vita 版对比，仅允许 MIDI 合成器差异。

---

## 7. 风险登记表

| # | 风险 | 影响 | 概率 | 缓解 |
|---|---|---|---|---|
| 1 | 资源文件名大小写不一致（sm1 的 `Game.glb`/`GAME2.glb`） | SM1 在 Linux/Android 找不到资源直接崩 | 高 | 在 host 层做大小写不敏感查找兜底 |
| 2 | 用错 `ds.exe` 版本 | 重编译产物与运行时校验不符，游戏逻辑错乱或崩 | 中 | 构建前校验 MD5，写进构建脚本 |
| 3 | 去掉 `-fwrapv/-fno-strict-aliasing` | 随机性逻辑错误，极难排查 | 中 | 构建脚本固化，加注释锁定 |
| 4 | 音频线程与主循环抢锁 | 爆音、掉帧 | 中 | 锁范围只覆盖 `audio_mix`；用队列水位控制 |
| 5 | Android 触控映射不佳 | 可玩性差 | 高 | 提供布局自定义 + 蓝牙手柄优先 |
| 6 | 二进制体积（gen 产物 + 资源 + sf2） | APK 偏大（Vita 版 VPK 已 37.9MB） | 中 | sf2 可选下载 / 降低音色库采样；资源压缩 |
| 7 | 无 savestate 能力 | Android 后台被杀会丢进度 | 中 | 依赖游戏内存档 + onPause 引导保存 |
| 8 | 联机跨平台键盘映射差异 | 双人玩法不可用 | 低 | 锁步只传按键状态，映射在各自 host 层完成，天然解耦 |

---

## 8. 里程碑建议

| 阶段 | 目标 | 交付物 | 预计 |
|---|---|---|---|
| M0 | 用自备 ds.exe 跑通 headless，确认重编译链可用 | `build/demonstar` + 帧导出 | 0.5 人日 |
| M1 | SDL2 host 出窗口，能玩、能存、声音正常 | `DemonStar.exe` / Linux 二进制 / .app | 1~2 人日 |
| M2 | 手柄 + 双人同屏 + 缩放三档 | 桌面发布包 | 1 人日 |
| M3 | Android APK + 触控 | 可安装 APK | 4~7 人日 |
| M4 | 联机互通（桌面↔桌面，尝试桌面↔Vita） | 可选特性 | 1~2 人日 |

---

## 9. 当前执行环境说明（务实提醒）

本侧为云端 Linux（TencentOS 4.6，kernel 6.6）：

| 项 | 状态 |
|---|---|
| gcc 12.3 / python 3.11 / make / curl | 可用 |
| SDL2 开发库 | **未安装**，需现场装或源码编译 |
| pefile / capstone | 未安装，`pip install` 即可 |
| 原版 `ds.exe` 与 `*.glb` | **没有**，无法在本侧完成重编译与实机验证 |

也就是说：**重编译链和桌面 host 的代码工作可以在本侧完成并编译，但"能玩"必须由你提供原版游戏文件**。你把 `ds.exe`（以及上述 glb 资源）上传后，我可以直接在这边跑 M0，产出帧导出，再据此验证 M1 的 SDL host 是否行为一致。
*（内容由AI生成，仅供参考）*
