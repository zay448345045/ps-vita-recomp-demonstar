# oldroid — Demonstar : AE (Free) 0.1.0 Beta Build 3，可编译工程

本仓库的 `oldroid` 分支是一个**从成品 APK 反推还原**出来的可编译 Android 工程，而不是
DemonStar 的原生 C/C++ 重编译版本。还原对象是 AtomGit release：

```
https://atomgit.com/aztcd/demonstar/releases/download/oldroid.0.1.0.beta3/
    Demonstar%20_%20AE%20%28Free%29_0.1.0%20Beta%20Build%203.apk
```

APK 大小 63,076,465 字节，解压后 64,038,999 字节，223 个条目。

## 一、逆向结论

| 项目 | 结果 |
| --- | --- |
| 容器 | Apache Cordova 9.0.0（`classes.dex` 143 KB，字符串含 `Apache Cordova native platform version 9.0.0 is starting`） |
| 游戏本体 | Construct 2 HTML5 导出（`c2runtime.js` 274 KB + `data.js` 653 KB + `media/`） |
| 包名 | `com.OGR.ds_alpha_ads` |
| 版本 | versionCode `10315`，versionName `0.1.0 Beta Build 3` |
| SDK | minSdk `23`，原 compileSdk `29` |
| 入口 Activity | `com.OGR.ds_alpha_ads.MainActivity`，`launchMode=singleTop`，`screenOrientation=portrait`，`configChanges=0x00000FB4` |
| 原生库 | **无**。原 APK 内不含任何 `.so`，游戏 100% 跑在 WebView 里 |
| 声明插件 | `cordova-plugin-inappbrowser 4.0.0`（clobbers `cordova.InAppBrowser.open`）、`cordova-plugin-statusbar 2.4.3`（clobbers `window.StatusBar`） |
| 元数据里另列 | `cordova-custom-config 5.1.0`、`cordova-plugin-whitelist 1.3.4`、`cordova-plugin-wkwebview-engine 1.2.1` |
| 传输协议 | `assets/www/cordova-js-src/android/promptbasednativeapi.js` → prompt 桥（`gap:` / `gap_init:` / `gap_poll:` / `gap_bridge_mode:`） |

因为原包没有原生库，还原工程的正确形态是：**一个 WebView 宿主 + 原封不动的 `assets/www`**。
原始 HTML5 资源（174 个文件、61 MB：122 张 png、35 个 ogg、16 个 js、1 个 html）全部按原样放入
`android/app/src/main/assets/www/`，未做任何改动。

## 二、目录结构

组织方式参照 `skynettx/raptor` 与 `Alexbeav/raptor-reclawed`：仓库根持有唯一的 CMake 工程，
`android/` 下是 Gradle 应用模块并通过 `externalNativeBuild` 指回根 CMakeLists，随包工具放在 `tools/`。

```
.
├── CMakeLists.txt                    # 根 native 工程（demonator / glb20tool）
├── android/
│   ├── settings.gradle
│   ├── build.gradle                  # AGP 8.7.3，构建产物统一落到 android/distribution/
│   ├── gradle.properties
│   ├── gradlew, gradlew.bat, gradle/wrapper/
│   └── app/
│       ├── build.gradle              # namespace/版本/图标/asset 目录，可选 native 目标
│       ├── proguard-rules.pro
│       └── src/main/
│           ├── AndroidManifest.xml   # 由二进制 AXML 逐项还原
│           ├── java/com/OGR/ds_alpha_ads/
│           │   ├── MainActivity.java     # WebView 宿主（全屏、常亮、媒体自动播放）
│           │   └── CordovaBridge.java    # prompt 桥 + StatusBar / InAppBrowser 实现
│           ├── res/                  # 图标（取自 www/icon-256.png）、主题、字符串
│           └── assets/www/           # 原始 Construct 2 + Cordova JS 资源，未改动
├── tools/
│   ├── Demonator/                    # PopovEvgeniy/Demonator，GLB 伪存档提取（C）
│   └── GLB20-Tool/                   # ShellyHerself/GLB2.0-Tool，GLB 编辑/编译/解包（C++）
└── .github/workflows/android-debug.yml
```

## 三、还原时补写的部分

原 APK 里的原生壳是 `cordova-android 9` 的一整套 Java 类，本工程用最小实现替代，行为对齐：

1. **prompt 桥**（`CordovaBridge`）
   - `gap_init:` → 返回 bridge secret
   - `gap_bridge_mode:` → 应答
   - `gap_poll:` → 返回 native→JS 消息队列
   - `gap:` → 解析 `[secret, service, action, callbackId]` 执行并返回编码后的回调消息
   - 回调消息按 `NativeToJsMessageQueue` 的编码：`S/F` + keepCallback + status + ` ` + callbackId + ` ` + payload
2. **插件**：`StatusBar`（show/hide/isVisible/backgroundColorByHexString/style*）、
   `InAppBrowser`（open → 系统浏览器）、`CoreAndroid`（messageChannel 等一律应答）。
   其余未知 service 一律回成功，保证 cordova 能正常 fire `deviceready`。
3. **传输模式切换**：随包 `cordova.js` 默认 `EVAL_BRIDGE`，本宿主实现的是 polling，
   因此页面加载完成后注入一段脚本把 JS 侧切到 `POLLING`（失败重试最多 10 秒）。
4. **WebView 配置**：`file://` 下允许跨源 XHR（`setAllowFileAccessFromFileURLs` /
   `setAllowUniversalAccessFromFileURLs`）、`setMediaPlaybackRequiresUserGesture(false)`、
   DOM Storage、硬件加速、保持屏幕常亮、全屏无标题。

与原 APK 的已知差异：

- `compileSdk` 29 → 34，`targetSdk` 29 → 34（AGP 8.7 要求），`minSdk` 保持 23。
- `InAppBrowser` 用系统浏览器打开，未做内嵌 WebView。
- StatusBar 只实现可见性与背景色，`overlaysWebView` 之类被接受但忽略。
- 未引入 `cordova-android` 运行时 jar，因此没有 `CordovaActivity` 那套 `config.xml` 解析。

## 四、构建

### GitHub Actions（推荐）

`.github/workflows/android-debug.yml`：

- `apk` job：JDK 17 + Android SDK 34 + Gradle 8.9，执行 `gradle :app:assembleDebug`，
  产物路径 `android/distribution/oldroid/app/outputs/apk/debug/`。
- `native-tools` job：仅 `workflow_dispatch` 且勾选 `build_native_tools` 时运行，
  在宿主上编译 `demonator` 与 `glb20tool` 并跑一次帮助输出冒烟测试。

### 本地

```bash
# 只出 APK（无需 NDK）
cd android && ./gradlew :app:assembleDebug

# 同时把 tools 编进 APK（需要 NDK 27）
cd android && ./gradlew :app:assembleDebug -PbuildToolsNative=true

# 只编宿主工具
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build --parallel
```

## 五、tools 的定位

`tools/Demonator` 与 `tools/GLB20-Tool` 是 DemonStar 资源侧的辅助工具，用于处理原版
`Game.glb` / `ds.exe` 这类伪存档，与 HTML5 版游戏本体（`assets/www`）**互不依赖**：

- `demonator` — 从 GLB 里提取/回写资源（`copying.txt` 为 GPL，见各目录内许可证）。
- `glb20tool` — 列出、解包、合并、从松散文件重新编译 GLB。

两者在 Android 目标下会被重命名打包为 `lib/arm64-v8a/libdemonator.so`、
`lib/arm64-v8a/libglb20tool.so`（APK 里可执行文件只能以 `.so` 形式随 `lib/<abi>/` 分发）。

## 六、与 DemonStar 原生重编译项目的关系

本分支只承载 **Android 上的 HTML5 复刻版还原**。DemonStar 的静态重编译（`ds.exe` → `gen/*.c`
→ 原生 `libdemonstar.so`）在 `main` 分支，两者无共用代码，可并行存在。
