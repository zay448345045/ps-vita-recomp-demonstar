## DemonStar Unified

一个仓库、一次 CI，产出全部平台的构建：静态重编译运行时（Linux x86_64 / Linux arm64 / Windows x86_64 / ASan 变体）、Android NativeActivity APK、oldroid Cordova WebView APK、PS Vita VPK，以及 mod SDK、源码快照和游戏数据包。

**所有产物均由 GitHub Actions runner 现场构建并直接上传到本 Release**，不经过任何本地产物或第三方存储。

### 资产命名

| 资产 | 内容 |
| --- | --- |
| `demonstar-unified-linux-x64-*.tar.gz` | Linux x86_64 运行时 `bin/demonstar`、`demonator`、`glb20tool`、示例 mod |
| `demonstar-unified-linux-arm64-*.tar.gz` | aarch64 交叉编译运行时与工具 |
| `demonstar-unified-windows-x64-*.zip` | MinGW 交叉编译的 `demonstar.exe` 与工具 |
| `demonstar-unified-linux-x64-asan-*.tar.gz` | ASan + UBSan 版本，用于抓内存错误 |
| `demonstar-unified-android-aarch64-*.apk` | NativeActivity + AAudio 的原生运行时 |
| `demonstar-oldroid-webview-*.apk` | Cordova/Construct 2 HTML5 宿主 |
| `DemonStar.vpk` | PS Vita 包 |
| `demonstar-unified-src-*.tar.gz` | 完整源码（含 runner 内生成的 `gen/*.c`） |
| `demonstar-unified-gamedata-*.tar.gz` | 从零售 VPK 提取的游戏数据与重编译源码 |
| `demonstar-unified-modsdk-*.tar.gz` | mod 头文件、`modkit.py`、示例插件 |
| `BUILD-REPORT.md` | 本次运行的 job 结果与资产清单 |

### 运行

原生构建需要零售版 `ds.exe`（不含在本仓库中）：

```bash
tar xzf demonstar-unified-linux-x64-*.tar.gz
./bin/demonstar            # 从 games/ds1/ds.exe 读取，缺数据会明确报错退出
DS_GAME=sm1 ./bin/demonstar
```

调试开关（环境变量）：

| 变量 | 作用 |
| --- | --- |
| `DEMONSTAR_LOG_LEVEL` | `0`-`4`，日志级别，控制 `dbg_log.c` |
| `DEMONSTAR_LOG_JSON` | 设为文件路径时额外写 JSONL 事件流 |
| `DEMONSTAR_MODS` | 指定 mod 目录，覆盖默认的 `<game_dir>/mods` |
| `DS_LOG` | 原生 host 的原始输出日志 |

崩溃时会在 dump 目录生成 `crash-<pid>-<epoch>.log`，含信号/异常码、故障地址、符号化调用栈与日志尾部；`dbg_mem.c` 的受保护分配器可报告泄漏与 double free。

### 构建触发

```bash
gh workflow run unified-release.yml -f tag=unified-v2.0.0
```

或推送 `unified-v*` 标签。draft release 先建立，全部 job 结束后由 `publish` job 打开发布并附上 `BUILD-REPORT.md`。
