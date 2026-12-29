# myprintx C 版本

Python 版 [myprintx](../python/) 的 C 语言移植，覆盖除「日志副本」和「全局接管 print」外的全部功能：

* 颜色 / 样式 — 基础 ANSI 色、扩展色名、`#RRGGBB`、RGB、"bg_" 背景前缀、`bold` / `italic` / `underline`
* mode 快捷语义 — `info` / `warn` / `error` / `debug`，自动 tag 与默认色
* 格式化输出 — `format="json"` / `"list"` / `"auto"`
* 多参数与常用参数 — `items`（对应 `*args`）、`sep`、`end`、`file`、`flush`
* 自动前缀 — 日期 / 时间 / PID / 自定义标签 / 调用位置
* 显示开关 — 总开关 `set_show` 与分类开关 `show_debug` 等
* 快捷输出 — `info()`、`warn()`、`error()`、`exception()`、`debug()`
* 运行计时 — 手动 `timer_start` / `timer_end`、作用域 `MYPRINTX_TIMER_SCOPE`、函数 `timer_run`

## 文件

| 文件 | 说明 |
|---|---|
| `myprintx.h` | 唯一头文件，含全部 API 文档 |
| `myprintx.c` | 唯一实现文件（无测试、无 main） |

测试与演示在本目录：`tests/test_myprintx_color.c`、`tests/test_myprintx_ext.c`、`demo.c`。以下命令均在本目录（c/）内执行。

## 编译为共享库（so / dll）

```sh
# Linux / macOS：libmyprintx.so
gcc -shared -fPIC -O2 myprintx.c -o libmyprintx.so

# Windows (MinGW)：myprintx.dll（必须定义 MYPRINTX_BUILD_DLL 导出符号）
gcc -shared -O2 -DMYPRINTX_BUILD_DLL myprintx.c -o myprintx.dll

# Windows (MSVC)
cl /LD /O2 /DMYPRINTX_BUILD_DLL myprintx.c /link /OUT:myprintx.dll

# 可选：安装到系统
sudo cp libmyprintx.so /usr/local/lib/ && sudo cp myprintx.h /usr/local/include/
```

## 使用共享库

```sh
# 编译你的程序并链接（-I 指向 myprintx.h 所在目录，-L 指向库文件所在目录）
gcc -I/path/to/c your_app.c -L/path/to/c -lmyprintx -o your_app

# 运行时定位 .so（任选其一）
export LD_LIBRARY_PATH=/path/to/c   # Linux
export DYLD_LIBRARY_PATH=/path/to/c # macOS
# 或：sudo ldconfig（安装到 /usr/local/lib 后）
# Windows：把 myprintx.dll 放在 exe 同目录
```

使用 DLL 的程序编译时定义 `MYPRINTX_USE_DLL`（导入符号）；直接链接静态源文件的程序无需任何宏。

## 直接编译进项目（无库文件）

```sh
gcc -I/path/to/c your_app.c /path/to/c/myprintx.c -o your_app
```

## 快速上手

```c
#include "myprintx.h"

int main(void) {
    /* 基本用法 */
    myprintx.print("普通输出", NULL, NULL, NULL, NULL);
    myprintx.print("成功", NULL, "green", NULL, "bold");
    myprintx.print("错误", NULL, "white", "red", NULL);

    /* 更多颜色 */
    myprintx.print("橙色", NULL, "orange", NULL, NULL);
    myprintx.print("十六进制颜色", NULL, "#FF8800", NULL, NULL);
    myprintx.print_rgb("RGB 颜色", NULL, 255, 136, 0);
    myprintx.print_rgb_bg("自定义背景", NULL, 16, 32, 48);
    myprintx.print("bg_ 前缀背景", NULL, "white", "bg_red", NULL);

    /* mode 快捷语义 */
    myprintx.print("系统初始化完成", "info", NULL, NULL, NULL);
    myprintx.print("数据库连接失败", "error", NULL, NULL, NULL);

    /* 多参数、sep、end */
    {
        const char *items[] = { "a", "b", "c", NULL };
        myprintx_print_opts opts = { .items = items, .sep = "-" };
        myprintx_print_ex(&opts);                       /* a-b-c */
    }

    /* 格式化输出 */
    {
        myprintx_print_opts opts = {
            .text = "{\"name\":\"demo\"}",
            .format = "json",                            /* JSON 美化 */
        };
        myprintx_print_ex(&opts);
    }

    /* 自动前缀 + 调用位置 */
    myprintx.patch_prefix(1, 1, "应用", 1, 0);
    MYPRINTX_PRINT_EX(.text = "启动成功", .fg_color = "green");
    /* [2026-12-30 02:27:18 | 应用 | demo.c:main():42] 启动成功 */
    myprintx.unpatch_prefix();

    /* 快捷输出与开关 */
    myprintx.info("系统初始化完成");       /* [INFO]  青色 */
    myprintx.warn("配置缺少字段");         /* [WARN]  黄色加粗 */
    myprintx.error("数据库连接失败");      /* [ERROR] 红色加粗 */
    myprintx.debug("缓存刷新完成");        /* [DEBUG] 白色 */
    myprintx.show_debug(0);                /* 只屏蔽 debug */
    myprintx.set_show(0);                  /* 屏蔽所有输出 */

    /* 计时（手动开始/结束） */
    myprintx.timer_start("下载");
    /* ... 工作 ... */
    double elapsed;
    myprintx.timer_end("下载", &elapsed);  /* [TIMER] 下载 | 耗时 0.001 秒 */
    myprintx.timer_clear();

    /* 作用域计时（对应 Python with myprintx.timer(...)） */
    MYPRINTX_TIMER_SCOPE(scope, "数据处理") {
        /* ... 被计时的代码 ... */
    }
    /* 离开作用域自动输出，耗时读 scope.elapsed */

    /* 函数计时（对应 Python @myprintx.timer(...)，仅限无参无返回函数） */
    myprintx.timer_run("计算", my_function, &elapsed);
    return 0;
}
```

## 命名空间风格（myprintx.print / myprintx.warn / ...）

库提供全局函数指针结构体实例 `myprintx`，支持与 Python 版一致的调用写法：

```c
myprintx.print("普通输出", NULL, NULL, NULL, NULL);
myprintx.print("成功", NULL, "green", NULL, "bold");
myprintx.info("系统初始化完成");          /* [INFO]  青色 */
myprintx.warn("配置缺少字段");            /* [WARN]  黄色加粗 */
myprintx.error("数据库连接失败");         /* [ERROR] 红色加粗 */
myprintx.exception("计算失败");           /* 附加 errno 描述 */
myprintx.debug("缓存刷新完成");           /* [DEBUG] 白色 */

myprintx.print_rgb("RGB", NULL, 255, 136, 0);
myprintx.print_ex(&(myprintx_print_opts){ .text = "扩展打印" });

myprintx.patch_prefix(1, 1, "应用", 0, 0);
myprintx.unpatch_prefix();

myprintx.set_show(0);                     /* 屏蔽所有输出 */
myprintx.set_show(1);
myprintx.show_debug(0);                   /* 只屏蔽 debug */

myprintx.timer_start("下载");
double elapsed;
myprintx.timer_end("下载", &elapsed);
myprintx.timer_clear();

char code[MYPRINTX_COLOR_MAX * 4];
myprintx.color_code("green", NULL, "bold", code, sizeof(code));
```

命名空间是唯一的调用风格：库内部实现全部为 static，`libmyprintx.so` 只导出 `myprintx` 一个符号（结构体实例），结构体为 `const`，成员不可修改。

## API 一览

| 成员 | 说明 |
|---|---|
| `myprintx.print(text, mode, fg, bg, style)` | 通用入口，等价 Python `print()` 颜色部分 |
| `myprintx.print_ex(opts)` | 扩展入口：items / sep / end / file / flush / prefix / format / 位置 |
| `MYPRINTX_PRINT_EX(...)` | 宏，自动填充 `__FILE__ / __func__ / __LINE__` 调用位置 |
| `myprintx.print_fg / print_hex_fg / print_rgb / print_rgb_bg / print_rgb2` | 颜色快捷方式 |
| `myprintx.info / warn / error / exception / debug` | 快捷输出 |
| `myprintx.patch_prefix / unpatch_prefix` | 自动前缀开关 |
| `myprintx.set_show / is_show` | 总开关 |
| `myprintx.show_debug / show_info / show_warn / show_error` | 分类开关 |
| `myprintx.timer_start / timer_end / timer_elapsed / timer_clear` | 运行计时（手动开始/结束） |
| `myprintx.timer_scope_begin / timer_scope_end` + `MYPRINTX_TIMER_SCOPE` 宏 | 作用域计时（对应 Python `with timer(...)`） |
| `myprintx.timer_run(name, func, &elapsed)` | 函数计时（对应 Python `@timer(...)`，无参无返回函数） |
| `myprintx.format_json / format_list` | 格式化函数（写入缓冲区，不打印） |
| `myprintx.color_code(fg, bg, style, buf, size)` | 仅生成 ANSI 序列，供嵌入自定义格式 |

## 颜色名

不区分大小写，与 Python 版一致：

* 基础色：`black` `red` `green` `yellow` `blue` `purple` `magenta` `cyan` `white`（`magenta` 与 `purple` 同码）
* 扩展色：`orange` `pink` `gray`/`grey` `brown` `lime` `teal` `navy` `gold` `violet` `indigo`
* 自定义：`#RRGGBB`；`bg_` 前缀表示背景色（如 `bg_red`、`bg_#101F30`）
* 未知颜色名和未知样式被忽略（不加色、不报错）

## 返回码

| 错误码 | 含义 | 对应 Python 语义 |
|---|---|---|
| `MYPRINTX_OK` | 成功 | — |
| `MYPRINTX_ERR_ARG` | 必需参数 NULL、mode / format 非法 | `ValueError` |
| `MYPRINTX_ERR_VALUE` | RGB 分量越界或 Hex 格式非法 | `ValueError` |
| `MYPRINTX_ERR_TYPE` | 颜色 / 前缀 / 计时器名超长 | `TypeError` |
| `MYPRINTX_ERR_BUF` | 缓冲区不足 / 内存分配失败 | — |
| `MYPRINTX_ERR_STATE` | 计时器重复开始 / 结束未启动的计时器 | `RuntimeError` |
| `MYPRINTX_ERR_IO` | 文件流写入或 flush 失败 | — |
| `MYPRINTX_ERR_MEMORY` | 内部动态内存分配失败 | — |

## 与 Python 版的差异

* 无全局接管：始终通过 `myprintx.*` 调用（C 无 builtins 机制）
* 无日志副本：需要写文件时用 `opts.file` 指向已打开的 `FILE*`，或自行重定向 stdout
* `exception()` 基于 `errno` 输出错误描述（C 无 traceback）
* 调用位置需配合 `MYPRINTX_PRINT_EX` 宏（`__FILE__ / __func__ / __LINE__`），无法自动回溯栈帧
* `show_pid` 自动模式不检测子进程（C 无 multiprocessing 概念）；需要显示 PID 时显式传 1
* JSON 美化由内置解析器完成：数字原样输出、非 ASCII 字符不转 `\uXXXX`、不接受单引号 / `NaN` / `Infinity`
* 全局状态（前缀配置、开关、计时器）非线程安全，与 Python 版一致
* `MYPRINTX_PRINT_EX` 是 C99 专用宏；C++ 请构造 `myprintx_print_opts` 后调用 `myprintx.print_ex()`
* `print_ex` 的文本与拼接缓冲区默认容量为 65536 字节，可在包含 `myprintx.h` 前定义 `MYPRINTX_OUTPUT_MAX` 覆盖
* JSON 美化器限制最大嵌套深度为 128；超过限制时 `format="json"` 保留原始文本，直接格式化 API 也按原始文本回退

## 测试

```sh
# 全部测试
gcc -I. -Wall -Wextra -std=c99 tests/test_myprintx_color.c myprintx.c -o /tmp/test_color && /tmp/test_color
gcc -I. -Wall -Wextra -std=c99 tests/test_myprintx_ext.c   myprintx.c -o /tmp/test_ext   && /tmp/test_ext

# 视觉验证
gcc -I. demo.c myprintx.c -o /tmp/demo && /tmp/demo
```
