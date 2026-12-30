# 写一个 DemonStar mod

mod 是一个动态库（`.so` / `.dll`），加载器从 `mods/<id>/` 读取，导出唯一入口 `ds_mod_query`。

## 最小骨架

```bash
python3 tools/modkit.py new my_mod --name my_mod --author you --desc "what it does"
python3 tools/modkit.py check my_mod
```

生成的 `my_mod.c` 只需返回一张描述表：

```c
#include "mod_api.h"

static int my_load(ds_mod_host_t *host) {
    host->overlay_add("mods/my_mod/assets");      /* 资产覆盖优先于原资源 */
    host->hook_install("TimeGetTime", my_clock);   /* 替换一个 Win32 导入 */
    host->on_frame(my_frame);                      /* 每帧回调 */
    return 0;
}

static const ds_mod_desc_t desc = {
    DS_MOD_API_VERSION, "my_mod", "My Mod", "1.0.0", "you", "demo",
    my_load, NULL, NULL, NULL
};

const ds_mod_desc_t *ds_mod_query(void) { return &desc; }
```

## host 能提供什么

`ds_mod_host_t`（ABI 版本 `DS_MOD_API_VERSION == 1`）：

| 字段 | 用途 |
| --- | --- |
| `log(level, fmt, ...)` | 写进统一日志与崩溃报告尾部 |
| `overlay_add(dir)` | 注册资产覆盖目录，先注册的优先 |
| `path_resolve(name, out, cap)` | 查询当前生效的资源路径 |
| `mem_read` / `mem_write` / `guest_alloc` | guest 内存读写与分配 |
| `hook_install(name, fn)` / `hook_lookup(name)` | Win32 导入 hook，可链式 |
| `on_frame(cb)` | 每帧回调，在 host present 线程执行 |
| `ticks_us()` / `game_id()` / `save_dir()` | 时间、当前游戏、存档目录 |

## 规则

- 所有 `mod_load()` 先于任何 `mod_start()`，因此跨 mod 的 hook 一定在游戏运行前装好。
- 单个 mod 失败只记录日志并跳过，不能把游戏带下去。
- 资产覆盖同时搜索 `<overlay>/<basename>` 与 `<overlay>/newstuff/<basename>`，`kernel32` 的路径解析会优先走覆盖层。
- PS Vita 上不加载动态库，mod 只在 Linux / Windows / Android 生效。
