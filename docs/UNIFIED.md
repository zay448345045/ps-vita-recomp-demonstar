# 统一工程结构

单一源码树，多个后端，一套调试与 mod 基础设施。

```
core/            重编译运行时（guest 内存、kernel32/user32/dsound 等 shim、mod 挂载点）
gen/             runner 内由 tools/recomp.py 生成，不提交
hosts/
  linux/         无窗口参考 host（帧 dump、脚本输入，便于 CI 验证）
  win32/         Win32 host：GDI 调色板显示、waveOut 音频、键盘 + WinMM 手柄
  android/       NativeActivity + ANativeWindow + AAudio
  webview/       Cordova/Construct 2 HTML5 宿主（原 oldroid 包还原）
  vita/          vitasdk + 裸 Makefile（VitaSC 无可靠 CMake toolchain）
debug/           dbg_* 调试库
mod/             mod 加载器、资产覆盖层、import hook、帧回调
tools/           recomp.py / gen_stubs.py / fetch_vpk.py / pack_release.py / modkit.py
                 demonator（GLB 提取）、glb20tool（GLB 编辑/合并）
docs/            移植计划、构建与 mod 文档
```

## 混合交叉编译

| 目标 | 编译方式 | 触发 |
| --- | --- | --- |
| linux-x64 | 本机 gcc + CMake/Ninja | `DS_PLATFORM=linux` |
| linux-arm64 | `aarch64-linux-gnu-gcc` 交叉 | `cmake/toolchain-arm64.cmake` |
| windows-x64 | `x86_64-w64-mingw32-gcc` 交叉 | `cmake/toolchain-mingw.cmake` |
| android-aarch64 | NDK clang，由 Gradle 驱动 CMake | `hosts/android/gradle` |
| vita | `arm-vita-eabi-gcc` + 裸 Makefile | `hosts/vita/Makefile` |
| webview | 纯 Java/资源，无 native | `hosts/webview` |

"混合"指的是同一次运行内既交叉编译（arm64、mingw、NDK、VitaSC），又在本机原生编译，并且共享同一份 `core/`、`debug/`、`mod/` 与同一份 runner 现场生成的 `gen/*.c`。任何一个平台的行为差异都必须能在另一个平台上复现。

## 运行时契约

`core/host.h` 是唯一的平台边界，每个 host 必须实现：

- `host_vlog` / `host_fatal`：日志与致命错误
- `host_ticks_ms` / `host_ticks_us` / `host_sleep_ms`：时间
- `host_game_dir` / `host_save_dir`：数据与存档目录
- `host_video_init` / `host_present(pix,w,h,pitch,pal)`：8bpp 索引帧 + 调色板
- `host_audio_init` / `host_audio_lock` / `host_audio_unlock` / `audio_mix`：44.1kHz 立体声 s16
- `host_poll(host_input_t*)`：输入（含第二手柄与触摸）
- 可选：`host_soundfont_path`、`host_net_send` / `host_net_recv`

编译必须保留 `-fno-strict-aliasing -fwrapv`，重编译代码依赖这一点。

## 调试设施

| 模块 | 提供 |
| --- | --- |
| `debug/dbg_log.c` | 分级日志、ring buffer tail、JSONL sink、hexdump、`dbg_frame_mark` |
| `debug/dbg_backtrace.c` | glibc `backtrace`、bionic `_Unwind_Backtrace`、Win32 `CaptureStackBackTrace` |
| `debug/dbg_crash.c` | POSIX `sigaction`(SA_SIGINFO/SA_ONSTACK) 与 Win32 `SetUnhandledExceptionFilter` 崩溃报告 |
| `debug/dbg_mem.c` | 带哨兵的受保护分配器、泄漏与 double free 检测 |

## 不提交的内容

`gen/`、`games/*` 中的零售数据、构建产物均不进入仓库：runner 每次从 Release 上的 VPK 重新提取并重新生成，保证运行时与 `ds.exe` 严格对应。
