---
AIGC:
    Label: "1"
    ContentProducer: 001191440300708461136T1XGW3
    ProduceID: 86485237ec2b137506b3cf57f77ae49b_92ded9e7051611f292fc5254008d8a86
    ReservedCode1: f6Sgfx6CH2KS59iu2RSG7n/Q5Sw//3jMdN2CQjTn0w9Jbg/KfUPV6rACDMxAhYQ6cjvAGsXBW+DZA/+yV6kNUr6hoSy3i1/mF6RAW6yfWIwX/FKoIOfi6xLZSL2RgGthoCe5ZGFIitprqyl4EuAel5aZypyevvS2CcHzNL1mcgQiCVoOWSXVS0LfPhc=
    ContentPropagator: 001191440300708461136T1XGW3
    PropagateID: 86485237ec2b137506b3cf57f77ae49b_92ded9e7051611f292fc5254008d8a86
    ReservedCode2: f6Sgfx6CH2KS59iu2RSG7n/Q5Sw//3jMdN2CQjTn0w9Jbg/KfUPV6rACDMxAhYQ6cjvAGsXBW+DZA/+yV6kNUr6hoSy3i1/mF6RAW6yfWIwX/FKoIOfi6xLZSL2RgGthoCe5ZGFIitprqyl4EuAel5aZypyevvS2CcHzNL1mcgQiCVoOWSXVS0LfPhc=
---



# DemonStar 仓库内容分析报告

- 分析对象：AtomGit `aztcd/demonstar`（仓库 ID 11719249）
- 分析时间：2026-12-31
- 数据来源：AtomGit OpenAPI v5（`/api/v5/repos/aztcd/demonstar`）、GitHub REST API（上游 disp06 / zay448345045 仓库）、仓库 Release 实际资产解包
- 分析方法：全量拉取 49 个源文件（含二进制）、逐文件 blob 哈希比对、Release APK 解包审计、12 条镜像/加速通道实测

---

## 1. 结论摘要

| # | 结论 | 依据 |
|---|---|---|
| 1 | 这是一个 **PS Vita 原生移植 / x86→C 静态重编译项目**，对象是 1998《DemonStar》与 2002《Secret Missions 1》 | README、rt/ 运行时、tools/recomp.py |
| 2 | 本仓库是 **GitHub 上游的镜像同步仓**，不是原创仓 | README 明确写明上游 `disp06/ps-vita-recomp-demonstar`，7 次提交中 4 次是 sync 导入 |
| 3 | 镜像 **落后上游 13 个文件**，含全部 Android 工程（`android/` 6 个）、`rt/host_android.c`、统一发布流水线 | blob 清单比对：上游 60 / 镜像 49 |
| 4 | 镜像侧 `android-release.yml` 在结构上 **永远构建不出 APK**：`android/` 目录不存在，probe 步骤 `found=false` 直接跳过 | 工作流探测逻辑 vs 实际文件树 |
| 5 | Release 里的 63 MB APK **不是本项目产物**，是第三方闭源粉丝移植版 `com.OGR.ds_alpha_ads`（Cordova/WebView 壳） | APK 解包：包名、`assets/www/cordova.js`、无 `lib/` 原生库 |
| 6 | `.gitignore` 被错误替换为 **Ada 语言模板**（`*.ali`），未忽略 `gen/`、`build/`、`vbuild/`、`games/*/*`、`*.vpk`、`*.sf2` | 与上游 .gitignore 逐行 diff |
| 7 | 全仓技术实质：**6543 行运行时 + 1468 行工具链**，平台差异收敛在 `rt/host.h` 的 11 个函数 | 代码统计与接口清单 |

---

## 2. 仓库坐标与来源链

### 2.1 基本属性

| 项 | 值 |
|---|---|
| full_name | `aztcd/demonstar` |
| 可见性 / 状态 | 公开 / `开始` |
| 仓库 ID | 11719249 |
| 默认分支 | `main` |
| 创建时间 | 2026-12-30 11:12:37 +08:00 |
| 许可证 | AGPL-3.0（661 行完整文本） |
| 语言构成 | C 78.7%、Python 17.56%、Markdown 3.48%、Shell 0.26% |
| 提交数 | 7（`031fad57` Initial commit → `96ea3f46` docs: add rendered porting plan page） |
| Star / Fork / Issue | 0 / 0 / 0 |
| 代码体量 | rt/ 295,886 B、tools/ 66,331 B、docs/ 49,628 B、vita/ 52,123 B、.github/ 11,686 B；`games/` 仅 2 个 `.keep` 占位，0 字节 |

### 2.2 上游链路（三方关系）

```
disp06/ps-vita-recomp-demonstar（原作者，42 文件，v1.05，最后推送 2026-12-15）
        └─ fork → zay448345045/ps-vita-recomp-demonstar（60 文件，最后推送 2026-12-30，unified-v2.0.2）
                        └─ 镜像同步 → AtomGit aztcd/demonstar（49 文件，2026-12-30 导入）
```

- 提交历史显示同步节奏：`f5951429` 导入 1.05 源码 → `d50e7a80` 重写 README → `3ccf0765` 同步 2 条 workflow → `96ea3f46` 新增渲染版移植方案页。
- GitHub 侧不存在 `aztcd/demonstar` 同名仓（404），镜像方向为单向 GitHub → AtomGit。
- 上传凭据形态：AtomGit 的 SSH 地址实际指向 `git@gitcode.com:aztcd/demonstar.git`，HTTP 走 `atomgit.com`。

---

## 3. 内容全景：49 个文件 / 6 个功能区

| 区 | 文件数 | 体量 | 职责 |
|---|---|---|---|
| `rt/` | 23 | 6,543 行（其中第三方 `tsf.h` 2,079 行，自研 4,464 行） | Win32 / DirectX 兼容运行时与平台 host 层 |
| `tools/` | 5 | 1,468 行 | PE 分析、x86→C 重编译、stub 生成、统计、音色库拉取 |
| `docs/` | 3 | 385 + 822 行 | 跨平台移植方案（Markdown 版 + 渲染 HTML 版） |
| `vita/` | 5 | 3 张 PNG + 模板 + 许可 | PS Vita 图标、livearea 启动图、第三方许可清单 |
| `.github/workflows/` | 2 | 344 行 | Android 构建发布、GitHub→AtomGit Release 同步 |
| 根目录 | 7 | — | README、CHANGELOG、LICENSE、tools.md、build.sh、3 个 Makefile、.gitignore |
| `games/ds1`、`games/sm1` | 2 | 0 B | 原版游戏文件占位（`.keep`），不含任何商业素材 |

---

## 4. 文档层逐项分析

### 4.1 `README.md`（2,467 B，镜像自写）

与上游 README（6,199 B）是**两份不同文档**（blob 哈希不同）。镜像版是中文重写，补充了上游来源、MD5 指纹表、构建三条命令、跨平台方向与版权声明；上游版则是面向玩家的英文文档，含 Vita 安装步骤、完整按键映射表、双机 ad hoc 联机说明。

镜像版固化的关键契约：

| 游戏 | 文件 | MD5 |
|---|---|---|
| DemonStar (1998) | `PROGRAM/ds.exe` | `a84f0408db9e46204226688f71e10b70` |
| Secret Missions 1 (2002) | `ds.exe` | `1fc3b043f0c881062ced47a64bf92737` |

### 4.2 `docs/PORTING_PLAN.md`（19,776 B / 385 行）

全仓最高价值文档，是本次"是否值得再做平台移植"的判断依据：

- 结构：结论先行 → 法律边界 → 代码分层 → host 接口契约 → 8 项实现难点 → P0/P1/P2 路线 → 构建与验收 → 8 条风险登记 → 5 个里程碑。
- 核心判断：**离跨平台只差一个 host 层**；`gen/*.c`（重编译产物）与 `rt/*.c` 基本不用改，新增 `host_xxx.c`（400~900 行）即可。
- 工作量估算：桌面三平台 1~2 人日、Android 4~7 人日。
- 硬约束：必须自备匹配 MD5 的原版 `ds.exe`；必须保留 `-fno-strict-aliasing -fwrapv`。
- 已预判的 8 条风险中，第 1 条（sm1 文件名大小写 `Game.glb` / `GAME2.glb` 并存，Linux/Android 下 fopen 失败）在代码层确实存在，`kernel32.c` 走 `host_game_dir()` + fopen 直连，未见大小写兜底。
- 文首带 AIGC 标识块（`Label: "1"`、`ContentProducer: 001191440300708461136T1XGW3` 等）。

### 4.3 `docs/index.html`（29,852 B / 822 行）

上述方案文档的渲染版单页站点，配 `.nojekyll`，可通过 GitHub Pages / AtomGit Pages 直接发布。内容与 Markdown 版一致，属同源双形态发布。

### 4.4 `tools.md`（13,075 B，镜像独有）

不是常规工程文档，而是**两份对话式调研稿的落盘**：

1. 《恶魔之星》安卓移植生态调研：开源社区无完整反编译/引擎重制项目（仅有 `PopovEvgeniy/Demonator` 的 .GLB 解包工具，2026-12 归档只读）；官方有 Scott Host 的商业重制版；闭源粉丝移植版为 OGR Studio 的 `com.OGR.ds_alpha_ads`，**最高版本 0.1.0 Beta Build 3**；替代方案为 Winlator / ExaGear。
2. 低 Token 逆向移植策略：复用 `skynettx/raptor` 同源参考、Ghidra Headless 批量导出、clang 编译门禁、映射到 SDL2 + OpenGL ES 2.0 调色板着色器，附带一段 `ghidra_export.py` 脚本。

> 这份文件解释了下文第 8 节那颗 APK 的来龙去脉：镜像作者正是先调研到 OGR 版 0.1.0 Beta Build 3，随后把该 APK 挂到了本仓 Release。

### 4.5 `CHANGELOG.md`（574 B）

仅覆盖上游 v1.04 / v1.05 两条：1.05 将两款游戏并入单个独立 VPK、保留 TITLE_ID `DMST00001` 与存档路径、保留双机 ad hoc / 同 Wi-Fi 联机；1.04 移除会导致启动器崩溃（C2-12828-1）的蓝牙 P2 选项。

---

## 5. CLI 工具链（6 个可执行入口）

| 工具 | 行数 | 输入 | 输出 | 说明 |
|---|---|---|---|---|
| `tools/recomp.py` | 1,070 | `ds.exe` + gameid | `gen/<id>_code*.c`、`gen/<id>_tables.c` | 核心重编译器：x86→C 逐函数翻译，寄存器映射为局部变量，标志位惰性求值，x87 用 double 模拟，导入表直连运行时，间接调用走分派表；内含 `FuncGen`（65 起）/`Recomp`（994 起）两个主类与条件码别名表 |
| `tools/pe.py` | 306 | PE 文件 | 函数集合、基本块、跳转表 | PE 加载与递归下降分析：`Image`/`Func`/`Analyzer`，含数据段代码指针扫描与 switch 表识别 |
| `tools/gen_stubs.py` | 63 | `<id>_shims.txt` ×2 | `gen/stubs.c` | 按导入函数生成 C stub，`cpp_argbytes` 处理参数字节数 |
| `tools/stats.py` | 22 | PE 文件 | 覆盖率报告 | 统计函数数、坏函数数、指令直方图、代码字节覆盖率、未解析间接跳转 |
| `tools/fetch_soundfont.sh` | 7 | — | `GeneralUser-GS.sf2` | 浅克隆 `mrbumpy409/GeneralUser-GS` 取音色库（MIDI 音乐依赖） |
| `build.sh` | 14 | 参数 `linux`/`vita` | `build/demonstar` / `vbuild/DemonStar.vpk` | 串起 recomp → gen_stubs → make 三段 |

配套构建文件：

| 文件 | 关键内容 |
|---|---|
| `Makefile.vita` | `-mcpu=cortex-a9 -mfpu=neon`、`-fno-strict-aliasing -fwrapv`、并行后台编译每个 `gen/*_code*.c` 后 `ar` 归档；`GAME_FILES` 11 个素材按大小写原样打包；`vita-pack-vpk` 打包 icon/livearea/素材/sf2/许可 |
| `Makefile.linux` | headless 测试构建，无窗口，供 CI 与联机对拍 |
| `Makefile.armlinux` | ARM Linux 静态（arm-linux-gnueabihf）雏形，缺 fbdev/DRM + ALSA host |

`build.sh` 全流程：

```bash
python3 tools/recomp.py games/ds1/ds.exe ds1 gen
python3 tools/recomp.py games/sm1/ds.exe sm1 gen
python3 tools/gen_stubs.py gen/ds1_shims.txt gen/sm1_shims.txt
./build.sh linux   # → build/demonstar（headless）
./build.sh vita    # → vbuild/DemonStar.vpk（需 VITASDK + sf2）
```

---

## 6. 运行时层 `rt/` 模块职责

| 模块 | 行数 | 职责 |
|---|---|---|
| `tsf.h` | 2,079 | TinySoundFont 头（MIT），MIDI 合成 |
| `host_vita.c` | 738 | PS Vita host：sceDisplay / SceCtrl / SceAudio / ad hoc |
| `user32.c` | 523 | 窗口、消息循环、键盘状态 |
| `netplay.c` | 425 | 双人延迟锁步联机 + 校验和检测 |
| `kernel32.c` | 384 | 文件、注册表、堆、时间 → `host_game_dir()` / `host_save_dir()` |
| `ddraw.c` | 368 | DirectDraw 仿真，8bpp 调色板表面 → flip 时调 `host_present()` |
| `rt_core.c` | 362 | guest 内存池（64 MB）、寄存器上下文、FPU、字符串操作、分派 |
| `dsound.c` | 248 | DirectSound 仿真 + 软件混音（44.1 kHz 立体声 s16） |
| `winmm.c` | 232 | MIDI 播放，对接 `synth_tsf.c` |
| `host_linux.c` | 206 | **headless** 测试 host（非玩家版）：脚本输入、帧导出、WAV 录制、UDP 联机对拍 |
| `misc.c` | 146 | 杂项 API |
| `dinput.c` | 133 | 键盘/手柄状态 |
| `gdi32.c` | 129 | 字体、位图 |
| `font.c` | 100 | 位图字体 |
| `main.c` | 80 | 入口：分配 guest 内存、`load_pe`、`rt_init`、跳 entry |
| `synth_tsf.c` | 71 | TinySoundFont 后端 |
| `host.h` | 43 | **唯一平台边界**：11 个必须函数 + `host_input_t` + `HOST_AUDIO_RATE` |
| 其他 | — | `rt.h`、`win32.h`、`games.h`、`netplay.h`、`synth.h`、`synth_null.c`（静音降级） |

`host_input_t` 已预留 `touch/tx/ty` 字段（注释标明 unused），说明 Android 触控改动的接口位早在 Vita 版就留好了。

---

## 7. CI 流水线

### 7.1 镜像侧 2 条（现状）

| 工作流 | 行数 | 触发 | 关键逻辑 | 实测结论 |
|---|---|---|---|---|
| `android-release.yml` | 211 | `workflow_dispatch`（tag 必填）、`push tags v*-android` | 探测 `android/settings.gradle.kts` 或 `app/build.gradle*` → `assembleRelease` → 收集 `dist/*.apk` → upload-artifact → `softprops/action-gh-release`（prerelease） | **必然空转**：仓库无 `android/` 目录，probe 输出 `found=false`，仅写一条 "未检测到 Android 工程，跳过 APK 构建" 到 Step Summary |
| `sync-release-atomgit.yml` | 133 | `release: published`、`workflow_dispatch`（tag） | Node 20 → 装 `@hust-open-atom-club/atomgit-cli` → `ag auth login --with-token` → `gh release download` → `ag release create/edit` → `ag release upload` | 依赖 secret `ATOMGIT_TOKEN`；目标仓 `aztcd/demonstar` 硬编码 |

这条链路说明：镜像侧不产出 Android 包，只负责"把 GitHub Release 的资产搬到 AtomGit Release"。第 8 节那颗 63 MB APK 正是通过该路径（或手工）落到了 AtomGit。

### 7.2 上游独有 5 条（镜像缺失）

| 工作流 | 行数 | 作用 |
|---|---|---|
| `release-unified.yml` | 447 | 统一发布：prepare → recomp → native（cmake，多平台矩阵）/ android（gradle `assembleDebug`）/ webview / vita（条件）/ src（源码包）/ modsdk → publish（BUILD-REPORT.md） |
| `npm-publish-github-packages.yml` | 453 | 发布到 GitHub Packages |
| `oldroid-debug.yml` | 84 | oldroid（WebView）调试包构建 |
| `android-debug.yml` | 67 | Android debug APK（NDK + CMake） |

上游 `unified-v2.0.2` Release 实际产出 11 个资产，可见其工程化程度已远超镜像：`demonstar-unified-android-aarch64-v2.0.2.apk`（42.8 MB）、`demonstar-oldroid-webview-v2.0.2.apk`（62.8 MB）、`demonstar-unified-linux-arm64.tar.gz`、`demonstar-unified-linux-x64.tar.gz`、`...-asan.tar.gz`、`demonstar-unified-windows-x64.zip`、`demonstar-unified-modsdk-v2.0.2.tar.gz`、`demonstar-unified-src-v2.0.2.tar.gz`（101.6 MB）、`demonstar-unified-gamedata-v2.0.2.tar.gz`（40.4 MB）、`DemonStar.vpk`、`BUILD-REPORT.md`。

---

## 8. Release 资产审计（重要发现）

### 8.1 资产清单

| 资产 | 大小 | 归属判定 |
|---|---|---|
| `oldroid.0.1.0.beta3.zip` / `.tar.gz` / `.tar.bz2` / `.tar` | 各约 6 KB | GitHub 自动生成的源码归档，**内容对应 v1.05 时期的旧提交快照**，非本次 APK 源码 |
| `Demonstar _ AE (Free)_0.1.0 Beta Build 3.apk` | 63,076,465 B（SHA-256 `77c2de8a…462b`） | **第三方闭源 APK，与本项目无技术关联** |

### 8.2 APK 解包实证

| 检测项 | 结果 |
|---|---|
| 包名 | `com.OGR.ds_alpha_ads` |
| 应用名 | `Demonstar : AE (Free)` |
| 入口 | `com.OGR.ds_alpha_ads.MainActivity` |
| 权限 | `android.permission.INTERNET` |
| 技术栈 | **Cordova / WebView 壳**：`assets/www/cordova.js`、`cordova_plugins.js`、`c2runtime.js`、`data.js`、`index.html`、`jquery-2.1.1.min.js` |
| 原生库 | **无 `lib/` 目录、无任何 .so**（纯 Java + 网页运行时） |
| 条目构成 | 223 条：assets 174、res 43、META-INF 3、classes.dex、resources.arsc |
| 体积构成 | 主要为 `assets/www/media/*.ogg` 音轨（单曲 2~6 MB，合计约 50 MB），另有 `images/static.png` 3.09 MB |
| 与上游产物对比 | 上游 `demonstar-oldroid-webview-v2.0.2.apk` 为 62,825,374 B，与本资产 63,076,465 B **不同**，非同一构建 |

### 8.3 结论

该 APK 与 OGR Studio 2018–2020 年的闭源粉丝移植版特征完全吻合（`tools.md` 中已记录其包名与"最高更新至 0.1.0 Beta Build 3"），是**第三方闭源商业衍生作品的再分发**，与仓库主体（Vita 静态重编译、C 代码、AGPL-3.0）无任何代码或构建关系。

风险：
1. **合规**：AGPL-3.0 仓库内挂载他人闭源 APK，且该 APK 含 DemonStar 商业素材（音乐、图像），与 README/PORTING_PLAN 反复强调的"仓库不含游戏本体、不得分发商业素材"直接冲突。
2. **误导**：访问者会把该 Release 当作本项目 Android 移植成品，实际该项目 Android 版仅存在于上游 fork 的 `unified-v2.0.2`。
3. **版本倒挂**：Release tag 名为 `oldroid.0.1.0.beta3`，比仓库自身 v1.05 语义体系完全不同，无法对应。

---

## 9. 镜像与上游差异矩阵

| 类别 | 数量 | 明细 |
|---|---|---|
| 内容完全一致（blob SHA 相同） | 45 | `rt/` 全部、`tools/` 全部、`vita/` 全部、`docs/` 全部、`CHANGELOG.md`、`Makefile.*`、`build.sh`、2 条 workflow |
| 内容不同 | 2 | `README.md`（镜像中文重写）、`.gitignore`（镜像被替换为 Ada 模板，与工程无关） |
| 上游有、镜像缺失 | 13 | `android/`（6：`build.gradle.kts`、`settings.gradle.kts`、`gradle.properties`、`app/build.gradle.kts`、`app/src/main/AndroidManifest.xml`、`app/src/main/cpp/CMakeLists.txt`）、`rt/host_android.c`（528 行）、`rt/stub_gen.c`（17 行）、`tools/fetch_vpk.py`（51 行）、4 条上游 workflow |
| 镜像独有 | 2 | `LICENSE`（AGPL-3.0，上游无 license 文件）、`tools.md`（调研稿） |

### 9.1 缺失内容的技术价值

- **`rt/host_android.c`（528 行）**：PORTING_PLAN 里规划为 P1 的核心增量，上游已落地。对照 `android/app/src/main/cpp/CMakeLists.txt` 可确认：编译时**排除** `host_linux.c`、`host_vita.c`、`synth_null.c`、`stub_gen.c`，只链接 `host_android.c`，链接 `log android aaudio m`，ABI 仅 `arm64-v8a`，`NativeActivity` + `screenOrientation="landscape"`，`applicationId = com.demonstar.port`，`compileSdk/targetSdk 34`、`minSdk 26`。
- **`rt/stub_gen.c` + CMake 的 `if(NOT GEN_SOURCES)` 分支**：`gen/*.c` 为空时打包占位表，保证"无游戏数据也能编出可启动的 APK"，这是调试链的关键设计。
- **`tools/fetch_vpk.py`（51 行）**：从官方 `DemonStar-1.05.vpk` 里直接提取 `DemonStar/ds1/`、`DemonStar/sm1/` 与 `GeneralUser-GS.sf2` 到 `games/`，使 CI 无需人工提供商业文件即可跑通重编译——这是上游 CI 能自动出包的前提，镜像侧缺失后，镜像的构建链必须人工准备素材。

---

## 10. 镜像与加速通道实测

对同一文件（`rt/host_android.c` / `README.md`）实测 12 条通道：

| 通道 | 结果 | 说明 |
|---|---|---|
| `api.atomgit.com/api/v5/.../contents` + Bearer | 200 | 全量 49 文件抓取通道，稳定，偶发 429 需退避重试 |
| `api.atomgit.com/api/v5/.../raw/{path}` | 200 | 单文件直读 |
| `atomgit.com/{owner}/{repo}/`（网页 raw） | 200 | 可用 |
| `raw.githubusercontent.com` 直连 | 200 但间歇 SSL 握手超时 | 不稳定 |
| `ghproxy.net/https://raw.githubusercontent.com/...` | 200，耗时 2.51 s，哈希一致 | **可用镜像** |
| `gh-proxy.com/...` | 200，耗时 1.14 s，哈希一致 | **最快镜像** |
| `raw.gitcode.com` | 418 | 拒绝（需鉴权） |
| `ghfast.top` | DNS 解析失败 | 不可用 |
| `raw.gitmirror.com` | DNS 解析失败 | 不可用 |
| `hub.gitmirror.com` | DNS 解析失败 | 不可用 |
| `cdn.jsdelivr.net/gh/...` | SSL 握手超时（27.5 s） | 不可用 |
| `raw.kkgithub.com` | 证书校验失败 | 不可用 |
| `github.moeyy.xyz` | 网络不可达 | 不可用 |

交叉校验：`ghproxy.net` 与 `gh-proxy.com` 返回的 `host_android.c`（16,452 B）SHA-256 均为 `0bc7a385…`，与 GitHub API 内容一致，镜像可信。

---

## 11. 风险与整改建议

| # | 问题 | 等级 | 建议 |
|---|---|---|---|
| 1 | Release 挂载第三方闭源 APK（`com.OGR.ds_alpha_ads`，含商业素材） | 高 | 删除该资产与 `oldroid.0.1.0.beta3` tag，或改挂上游 `unified-v2.0.2` 的 `android-aarch64` 产物并注明来源 |
| 2 | `.gitignore` 为 Ada 模板，构建产物与游戏素材无忽略规则 | 中 | 用上游 15 行版本替换：`gen/`、`build/`、`vbuild/`、`abuild/`、`games/*/*`（保留 `.keep`）、`*.sf2`、`*.vpk`、`.gradle/`、`local.properties` 等 |
| 3 | 镜像漂移：缺 13 个文件（全部 Android 工程 + 统一流水线） | 中 | 以 `zay448345045` fork 的 `main` 为源重跑同步，或直接改 remote 为 upstream 并全量 fetch |
| 4 | `android-release.yml` 结构性空转 | 中 | 先补 `android/` 工程，或改造为"仅做 Release 资产转发"，避免误导 |
| 5 | sm1 素材大小写（`Game.glb` vs `GAME2.glb`）跨平台 fopen 失败 | 中 | 在 `kernel32.c` 的路径查找处加大小写不敏感兜底 |
| 6 | 许可证不一致：镜像 AGPL-3.0，上游两仓均无 license 文件 | 低 | 明确 fork 链条的许可继承关系，或保留 AGPL 并在 README 说明适用范围不含游戏素材 |
| 7 | `tools.md` 混入未清理的对话稿与外部链接 | 低 | 拆为 `docs/RESEARCH_*.md`，删除搜索跳转链接 |
| 8 | **本轮对话中 AtomGit 与 GitHub 访问令牌以明文出现** | 高 | 两个令牌请立即吊销并重新签发，改用 secret 注入或 `~/.atomgit/config.json` 读取，勿在会话中传递 |

---

## 12. 附：镜像文件清单（按体量排序，节选）

| 大小（B） | 行数 | 路径 |
|---|---|---|
| 92,719 | 2,079 | `rt/tsf.h`（TinySoundFont） |
| 51,527 | 1,070 | `tools/recomp.py` |
| 34,519 | 661 | `LICENSE` |
| 33,947 | 二进制 | `vita/sce_sys/livearea/contents/bg.png` |
| 31,372 | 738 | `rt/host_vita.c` |
| 29,852 | 822 | `docs/index.html` |
| 22,130 | 100 | `rt/font.c` |
| 22,047 | 523 | `rt/user32.c` |
| 19,776 | 385 | `docs/PORTING_PLAN.md` |
| 18,930 | 425 | `rt/netplay.c` |
| 15,768 | 384 | `rt/kernel32.c` |
| 13,075 | 141 | `tools.md` |
| 11,329 | 306 | `tools/pe.py` |
| 8,862 | 二进制 | `vita/sce_sys/livearea/contents/startup.png` |
| 7,582 | 210 | `.github/workflows/android-release.yml` |
| 2,467 | — | `README.md` |
| 574 | — | `CHANGELOG.md` |
| 0 | 0 | `games/ds1/.keep`、`games/sm1/.keep`、`docs/.nojekyll` |

全仓合计 49 个文件、530,529 字节。

完整机器可读清单见同目录 `demonstar_files.csv`。
*（内容由AI生成，仅供参考）*
*（内容由AI生成，仅供参考）*
