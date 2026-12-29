/*
 * myprintx —— C 语言版本（单头 + 单源）
 *
 * 移植自 Python 版 myprintx，覆盖除「日志副本」和「全局接管 print」外的功能：
 *   1. 颜色 / 样式：基础 ANSI 色、扩展色名、#RRGGBB、RGB、"bg_" 背景、bold/italic/underline
 *   2. mode 快捷语义：info / warn / error / debug（自动 tag + 默认色）
 *   3. 格式化输出：format = "json" / "list" / "auto"
 *   4. 自动前缀：日期 / 时间 / PID / 自定义标签 / 调用位置
 *   5. 显示开关：总开关 set_show 与分类开关 show_debug / show_info / show_warn / show_error
 *   6. 常用参数：多参数 items、sep、end、file、flush
 *   7. 运行计时：timer_start / timer_end / timer_elapsed
 *
 * 调用风格统一为命名空间形式（与 Python 版一致）：
 *   myprintx.print("hello", NULL, "green", NULL, "bold");
 *   myprintx.info("系统初始化完成");
 *   myprintx.timer_start("下载");
 *
 * 与 Python 版的差异（C 语言能力所限）：
 *   - 无全局接管：始终通过 myprintx.* 调用
 *   - 无日志副本：需要时由调用方自行写文件（.file 可指向任意 FILE*）
 *   - exception() 基于 errno 输出错误描述（C 无 traceback）
 *   - show_pid 的 auto 模式不检测多进程（直接不显示）；需要时显式传 1
 *   - 调用位置依赖 MYPRINTX_PRINT_EX 宏展开 __FILE__/__func__/__LINE__，
 *     无法像 Python 那样自动回溯栈帧
 *
 * 编译为库：
 *   gcc -shared -fPIC -O2 myprintx.c -o libmyprintx.so     # Linux/macOS .so
 *   gcc -shared -O2 -DMYPRINTX_BUILD_DLL myprintx.c -o myprintx.dll   # Windows .dll
 *
 * 直接编译进项目：
 *   #include "myprintx.h"
 *   myprintx.print("hello", NULL, "green", NULL, "bold");
 */

#ifndef MYPRINTX_H
#define MYPRINTX_H

#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Windows 导出控制：
 *   - 构建 DLL 时定义 MYPRINTX_BUILD_DLL，符号被导出
 *   - 使用 DLL 时（未定义 MYPRINTX_BUILD_DLL）定义 MYPRINTX_USE_DLL，符号被导入
 *   - 非 Windows 平台无影响
 */
#if defined(_WIN32) && defined(MYPRINTX_BUILD_DLL)
#define MYPRINTX_API __declspec(dllexport)
#elif defined(_WIN32) && defined(MYPRINTX_USE_DLL)
#define MYPRINTX_API __declspec(dllimport)
#else
#define MYPRINTX_API
#endif

/* ---------- 返回码 ---------- */
#define MYPRINTX_OK         0  /* 成功 */
#define MYPRINTX_ERR_ARG   (-1) /* 必需参数为 NULL，或 mode / format / 前缀参数非法 */
#define MYPRINTX_ERR_VALUE (-2) /* RGB 分量越界或 Hex 格式非法（对应 Python ValueError） */
#define MYPRINTX_ERR_TYPE  (-3) /* 颜色/前缀字符串过长（对应 Python TypeError） */
#define MYPRINTX_ERR_BUF   (-4) /* 输出缓冲区为 NULL 或空间不足 */
#define MYPRINTX_ERR_STATE (-5) /* 计时器状态错误：重复开始 / 结束未启动（对应 Python RuntimeError） */
#define MYPRINTX_ERR_IO    (-6) /* FILE 输出或 flush 失败 */
#define MYPRINTX_ERR_MEMORY (-7) /* 内部动态内存分配失败 */

/* 单个颜色参数的最大长度（含结尾 '\0'） */
#define MYPRINTX_COLOR_MAX 64
/* 自定义前缀 / 计时器名称的最大长度（含结尾 '\0'） */
#define MYPRINTX_NAME_MAX  64
/* print_ex 内部文本缓冲区容量，可在包含头文件前覆盖。 */
#ifndef MYPRINTX_OUTPUT_MAX
#define MYPRINTX_OUTPUT_MAX 65536U
#endif

/* ============================================================
 * 扩展打印参数类型（供 myprintx.print_ex 使用）
 * ============================================================ */

/*
 * 扩展打印参数。所有指针成员可为 NULL（含义见注释）；
 * 推荐用 C99 复合字面量构造，或配合 MYPRINTX_PRINT_EX 宏自动填充调用位置：
 *
 *   myprintx.print_ex(&(myprintx_print_opts){
 *       .text = "启动成功", .fg_color = "green",
 *       .loc_file = __FILE__, .loc_func = __func__, .loc_line = __LINE__
 *   });
 */
typedef struct myprintx_print_opts {
    /* 正文：items 为 NULL 时使用 text；两者都为 NULL 时输出空行 */
    const char *text;

    /*
     * 多参数（对应 Python print 的 *args）：NULL 结尾的字符串数组。
     * 与 text 二选一；同时给出时优先 items。
     * 配合 sep / format 使用，见下。
     */
    const char *const *items;

    const char *mode;      /* "info"/"warn"/"error"/"debug"，NULL 表示不用 */
    const char *fg_color;  /* 前景色，NULL 表示不启用（mode 默认色优先级更低） */
    const char *bg_color;  /* 背景色，NULL 表示不启用 */
    const char *style;     /* "bold"/"italic"/"underline"，NULL 或未知忽略 */

    /*
     * 前缀覆盖（对应 Python prefix 参数）：
     *   NULL   : 使用自动前缀（见 patch_prefix；未启用则无前缀）
     *   ""     : 本次不显示前缀
     *   其他值 : 覆盖本次前缀（含 ANSI 序列时自动补重置码）
     */
    const char *prefix;

    /*
     * 格式化输出（对应 Python format 参数，大小写不敏感）：
     *   NULL   : 原样输出
     *   "json" : text 需为合法 JSON 文本，按 2 空格缩进美化；
     *            非法 JSON 保持原样（对应 Python 语义）；
     *            items 则输出为 JSON 数组（每个元素按 JSON 字符串转义）
     *   "list" : 仅对 items 生效，按元素分行显示（text 时保持原样）
     *   "auto" : items 按 list 处理；text 能解析为 JSON 则美化，否则原样
     *   其他值 : 返回 MYPRINTX_ERR_ARG
     */
    const char *format;

    const char *sep;       /* items 连接符，NULL 等同 " "（对应 Python sep=None） */
    const char *end;       /* 行尾，NULL 等同 "\n"；传 "" 可不换行 */
    FILE *file;            /* 输出目标，NULL 等同 stdout */
    int flush;             /* 非 0 时输出后对 file 调用 fflush */

    /* 调用位置（show_location 开启且 loc_file 非空时显示；
     * 由 MYPRINTX_PRINT_EX 宏自动填充，一般无需手动设置） */
    const char *loc_file;
    const char *loc_func;
    int loc_line;
} myprintx_print_opts;

/*
 * 扩展打印宏：自动填充 loc_file / loc_func / loc_line，
 * 参数为复合字面量成员初始化列表（至少一项，如 .text = "..."）。
 * 等价手写：
 *   myprintx.print_ex(&(myprintx_print_opts){ __VA_ARGS__,
 *       .loc_file = __FILE__, .loc_func = __func__, .loc_line = __LINE__ })
 *
 * 示例：
 *   MYPRINTX_PRINT_EX(.text = "启动成功", .fg_color = "green");
 * 注意：该宏使用 C99 复合字面量，仅供 C 代码使用；C++ 调用请直接构造
 * myprintx_print_opts 并调用 myprintx.print_ex()。
 */
#define MYPRINTX_PRINT_EX(...) \
    myprintx.print_ex(&(myprintx_print_opts){ __VA_ARGS__, \
        .loc_file = __FILE__, .loc_func = __func__, .loc_line = __LINE__ })

/* ============================================================
 * 命名空间接口（唯一调用风格：myprintx.print / myprintx.warn / ...）
 * ============================================================ */

/* 作用域计时器状态（配合 timer_scope_begin / timer_scope_end 使用） */
typedef struct myprintx_timer_scope {
    char name[MYPRINTX_NAME_MAX]; /* 计时器名称 */
    double start;                 /* 开始时刻（内部单调时钟） */
    double elapsed;               /* 耗时秒数；begin 后为 -1.0，end 后有效 */
    int active;                   /* 1 计时中 / 0 未开始或已结束 */
} myprintx_timer_scope;

/*
 * 通过函数指针结构体提供与 Python 版一致的调用风格：
 *
 *   myprintx.print("hello", NULL, "green", NULL, "bold");
 *   myprintx.info("系统初始化完成");
 *   myprintx.warn("配置缺少字段");
 *   myprintx.error("数据库连接失败");
 *   myprintx.exception("计算失败");
 *   myprintx.debug("缓存刷新完成");
 *   myprintx.print_ex(&opts);
 *   myprintx.timer_start("下载");
 *   myprintx.timer_end("下载", &elapsed);
 *   ...
 *
 * 结构体为 const，成员不可修改；所有行为说明见各成员注释。
 */
typedef struct myprintx_namespace {
    /* ---- 1. 打印 ---- */

    /*
     * 通用打印入口，等价 Python 版:
     *   myprintx.print(text, fg_color=fg, bg_color=bg, style=style, mode=mode)
     *
     * 参数：
     *   text  : 正文（必需，NULL 返回 MYPRINTX_ERR_ARG）
     *   mode  : "info" / "warn" / "error" / "debug"（大小写不敏感），NULL 表示不用
     *   fg    : 前景色（颜色名 / "#RRGGBB" / "bg_xxx"），NULL 表示不启用
     *   bg    : 背景色（同上），NULL 表示不启用
     *   style : "bold" / "italic" / "underline"，NULL 或未知值忽略
     *
     * 输出到 stdout（正文后自动换行），返回 MYPRINTX_OK 或错误码。
     */
    int (*print)(const char *text, const char *mode,
                 const char *fg, const char *bg, const char *style);

    /*
     * 扩展打印：格式化 / 前缀 / sep / end / file / flush / 位置。
     * 各成员含义见 myprintx_print_opts 注释。
     */
    int (*print_ex)(const myprintx_print_opts *opts);

    /* 颜色快捷方式 */
    int (*print_fg)(const char *text, const char *mode,
                    const char *fg, const char *style);
    int (*print_hex_fg)(const char *text, const char *mode, const char *hex);
    int (*print_rgb)(const char *text, const char *mode, int r, int g, int b);
    int (*print_rgb_bg)(const char *text, const char *mode, int r, int g, int b);
    int (*print_rgb2)(const char *text, const char *mode,
                      int fr, int fgc, int fb, int br, int bgc, int bb);

    /* ---- 2. 快捷输出（对应 Python info / warn / error / exception / debug） ---- */

    int (*info)(const char *text);      /* [INFO]  青色 */
    int (*warn)(const char *text);      /* [WARN]  黄色加粗 */
    int (*error)(const char *text);     /* [ERROR] 红色加粗 */
    int (*exception)(const char *text); /* [ERROR] + errno 描述 */
    int (*debug)(const char *text);     /* [DEBUG] 白色 */

    /* ---- 3. 自动前缀（对应 Python patch_prefix / unpatch_prefix） ---- */

    /*
     * 启用自动前缀。前缀各段用 " | " 连接，顺序：
     * 日期时间（绿）、PID（黄）、自定义标签、位置（蓝）。
     *
     *   show_date     : 非 0 显示日期（YYYY-MM-DD）
     *   show_time     : 非 0 显示时间（HH:MM:SS）
     *   custom_prefix : 自定义标签文字，NULL 或 "" 表示无
     *   show_location : 非 0 显示调用位置（需配合 MYPRINTX_PRINT_EX 宏）
     *   show_pid      : 1 显示 pid=xxx；0 不显示；-1 自动（当前等同 0）
     *
     * 返回 MYPRINTX_OK；custom_prefix 超长返回 MYPRINTX_ERR_TYPE。
     */
    int (*patch_prefix)(int show_date, int show_time,
                        const char *custom_prefix,
                        int show_location, int show_pid);
    void (*unpatch_prefix)(void);

    /* ---- 4. 显示开关（对应 Python set_show / show_* 系列） ---- */

    void (*set_show)(int enable);   /* 总开关：0 屏蔽所有输出，非 0 恢复 */
    int (*is_show)(void);           /* 查询总开关 */
    void (*show_debug)(int enable); /* 分类开关：只影响对应 mode */
    void (*show_info)(int enable);
    void (*show_warn)(int enable);
    void (*show_error)(int enable);

    /* ---- 5. 运行计时（对应 Python timer / timer_start / timer_end） ---- */

    /* 启动命名计时器；同名已存在返回 MYPRINTX_ERR_STATE */
    int (*timer_start)(const char *name);

    /* 结束并输出 "[TIMER] 名称 | 耗时 1.235 秒"；不存在返回 MYPRINTX_ERR_STATE。
     * 秒数写入 *elapsed_out（可为 NULL）。 */
    int (*timer_end)(const char *name, double *elapsed_out);

    /* 查询运行中计时器的已耗秒数；不存在返回 -1.0（不结束计时） */
    double (*timer_elapsed)(const char *name);

    /* 释放全部计时器状态（不输出） */
    void (*timer_clear)(void);

    /* ---- 5b. 作用域计时（对应 Python timer() 上下文管理器） ---- */

    /*
     * 作用域计时器，对应 Python 的 with myprintx.timer("名称"):
     *
     *   myprintx_timer_scope scope;
     *   if (myprintx.timer_scope_begin(&scope, "数据处理") == MYPRINTX_OK) {
     *       ... 被计时的代码 ...
     *       myprintx.timer_scope_end(&scope);   // 输出耗时
     *   }
     *
     * C 无析构 / RAII，需要成对手动调用；提前 return / 跳出时请确保
     * 调用 end（或用 MYPRINTX_TIMER_SCOPE 宏，见下）。
     * elapsed 成员在 end 后有效（含结束时刻）；begin 后、end 前为 -1.0。
     * 重复 end 或未 begin 就 end 返回 MYPRINTX_ERR_STATE，不输出。
     */
    int (*timer_scope_begin)(myprintx_timer_scope *scope, const char *name);
    int (*timer_scope_end)(myprintx_timer_scope *scope);

    /* ---- 5c. 函数计时（对应 Python timer() 装饰器） ---- */

    /*
     * 包装无参函数，对应 Python 的 @myprintx.timer("计算")：
     *
     *   double load;
     *   myprintx.timer_run("计算", my_heavy_function, &load);
     *
     * 内部计时函数调用并输出 "[TIMER] 计算 | 耗时 x.xxx 秒"，
     * 耗时写入 *elapsed_out（可为 NULL），函数返回值透传给调用方。
     * 带参数 / 带返回值的函数无法在 C 中泛型包装，请改用
     * timer_scope_begin / end 包住调用点（效果与装饰器一致）。
     */
    int (*timer_run)(const char *name, void (*function)(void),
                     double *elapsed_out);

    /* ---- 6. 格式化辅助（写入缓冲区，不打印） ---- */

    /*
     * JSON 美化：合法 JSON 按 2 空格缩进写入 out；非法 JSON 原样复制。
     * 返回 MYPRINTX_OK；缓冲区不足返回 MYPRINTX_ERR_BUF；json 为 NULL 返回 ERR_ARG。
     */
    int (*format_json)(const char *json, char *out, size_t size);

    /*
     * 列表美化：items 为 NULL 结尾字符串数组，输出形如
     *   [
     *     apple,
     *     banana
     *   ]
     * 空数组输出 "[]"。返回码同上。
     */
    int (*format_list)(const char *const *items, char *out, size_t size);

    /* ---- 7. 颜色序列生成 ---- */

    /*
     * 仅生成 ANSI 转义序列（不打印），写入 buf（含结尾 '\0'）。
     * 序列形如 "\033[1;38;2;255;136;0m"，拼接顺序 style -> fg -> bg。
     * 全部未启用时写入空字符串。失败返回对应错误码，buf[0] 置 '\0'。
     */
    int (*color_code)(const char *fg, const char *bg, const char *style,
                      char *buf, size_t size);
} myprintx_namespace;

/*
 * 作用域计时宏（最接近 Python with 语法的形态）：
 *
 *   MYPRINTX_TIMER_SCOPE(scope, "数据处理") {
 *       ... 被计时的代码 ...
 *   }   // 离开作用域时自动输出耗时
 *
 * 展开说明：外层 for 用 scope##_entered_ 标志保证只进入一次（begin 在
 * 第一段执行，第二段条件在标志翻转后即假，避免 begin 被反复触发）；
 * 内层 for 在循环体结束后自动 end。与手动成对调用相同的限制：循环体内
 * return / goto 会跳过 end，这些路径请手动补调
 * myprintx.timer_scope_end(&scope)（重复 end 安全，返回
 * MYPRINTX_ERR_STATE 且不输出）。begin 失败时循环体不执行。
 * scope 为本宏定义的 myprintx_timer_scope 类型变量名。
 */
#define MYPRINTX_TIMER_SCOPE(scope, name)                                       \
    myprintx_timer_scope scope;                                                 \
    int scope##_entered_ = 0;                                                   \
    for (int scope##_ok_ = (myprintx.timer_scope_begin(&(scope), (name))        \
                            == MYPRINTX_OK);                                    \
         scope##_ok_ && !scope##_entered_;                                      \
         scope##_ok_ = 0)                                                       \
        if ((scope##_entered_ = 1, scope##_ok_))                                \
            for (int scope##_once_ = 1; scope##_once_;                          \
                 scope##_once_ = 0,                                             \
                 (void)((scope).active &&                                       \
                        myprintx.timer_scope_end(&(scope))))

/* 全局命名空间实例：myprintx.print / myprintx.warn / ... */
extern MYPRINTX_API const myprintx_namespace myprintx;

#ifdef __cplusplus
}
#endif

#endif /* MYPRINTX_H */
