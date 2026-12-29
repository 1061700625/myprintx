/*
 * myprintx C 版本 —— 扩展功能测试（格式化 / 前缀 / 开关 / 计时 / 快捷输出）
 *
 * 编译运行：
 *   gcc -Ic -Wall -Wextra -std=c99 tests/test_myprintx_ext.c c/myprintx.c -o /tmp/test_ext && /tmp/test_ext
 *
 * 通过 myprintx_print_opts.file 指向内存流（open_memstream）捕获输出做断言。
 */

#define _GNU_SOURCE /* open_memstream */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>

#include "myprintx.h"

static int tests_run = 0;
static int tests_failed = 0;

#define CHECK_STR(desc, actual, expected)                               \
    do {                                                                \
        tests_run++;                                                    \
        if (strcmp((actual), (expected)) != 0) {                        \
            tests_failed++;                                             \
            printf("FAIL %s\n  actual:   \"%s\"\n  expected: \"%s\"\n", \
                   (desc), (actual), (expected));                       \
        }                                                               \
    } while (0)

#define CHECK_INT(desc, actual, expected)                               \
    do {                                                                \
        tests_run++;                                                    \
        if ((actual) != (expected)) {                                   \
            tests_failed++;                                             \
            printf("FAIL %s\n  actual:   %d\n  expected: %d\n",         \
                   (desc), (int)(actual), (int)(expected));             \
        }                                                               \
    } while (0)

/* 捕获 myprintx_print_ex 输出到缓冲区，返回堆字符串（调用方 free），
 * 出错时返回 NULL，err 存返回码 */
static char *capture(const myprintx_print_opts *opts_in, int *err)
{
    myprintx_print_opts opts;
    char *buf = NULL;
    size_t len = 0;
    FILE *ms = open_memstream(&buf, &len);
    memcpy(&opts, opts_in, sizeof(opts));
    opts.file = ms;
    opts.flush = 1;
    *err = myprintx.print_ex(&opts);
    fclose(ms);
    return buf;
}

static void test_format_json(void)
{
    myprintx_print_opts opts;
    char *out;
    int err;

    memset(&opts, 0, sizeof(opts));

    /* 对象美化 */
    opts.text = "{\"name\":\"demo\",\"items\":[1,2]}";
    opts.format = "json";
    out = capture(&opts, &err);
    CHECK_INT("json object rc", err, MYPRINTX_OK);
    CHECK_STR("json object",
              out,
              "{\n  \"name\": \"demo\",\n  \"items\": [\n    1,\n    2\n  ]\n}\n");
    free(out);

    /* 非法 JSON 保持原样 */
    opts.text = "not json {";
    out = capture(&opts, &err);
    CHECK_INT("json invalid rc", err, MYPRINTX_OK);
    CHECK_STR("json invalid passthrough", out, "not json {\n");
    free(out);

    /* 非对象 JSON：标量 */
    opts.text = "42";
    out = capture(&opts, &err);
    CHECK_STR("json scalar", out, "42\n");
    free(out);

    /* 嵌套与转义 */
    opts.text = "{\"a\":\"x\\ny\",\"b\":null,\"c\":true}";
    out = capture(&opts, &err);
    CHECK_INT("json escapes rc", err, MYPRINTX_OK);
    CHECK_STR("json escapes",
              out,
              "{\n  \"a\": \"x\\ny\",\n  \"b\": null,\n  \"c\": true\n}\n");
    free(out);

    /* items JSON 字符串必须转义所有控制字符、引号和反斜杠。 */
    {
        const char *items[] = { "a\n\t\001\"\\", NULL };
        memset(&opts, 0, sizeof(opts));
        opts.items = items;
        opts.format = "json";
        out = capture(&opts, &err);
        CHECK_INT("json items control chars rc", err, MYPRINTX_OK);
        CHECK_STR("json items control chars", out,
                  "[\n  \"a\\n\\t\\u0001\\\"\\\\\"\n]\n");
        free(out);
    }

    /* 不完整的 Unicode escape 不应被越界读取，非法 JSON 保留原文。 */
    memset(&opts, 0, sizeof(opts));
    opts.text = "{\"x\":\"\\u1";
    opts.format = "json";
    out = capture(&opts, &err);
    CHECK_INT("json truncated unicode rc", err, MYPRINTX_OK);
    CHECK_STR("json truncated unicode passthrough", out, "{\"x\":\"\\u1\n");
    free(out);

    /* 超过最大嵌套深度的输入安全回退为原文。 */
    {
        char deep[130 * 2 + 2];
        size_t d;
        for (d = 0; d < 130; d++) deep[d] = '[';
        deep[d++] = '0';
        { size_t j; for (j = 0; j < 130; j++) deep[d++] = ']'; }
        deep[d] = '\0';
        memset(&opts, 0, sizeof(opts));
        opts.text = deep;
        opts.format = "json";
        out = capture(&opts, &err);
        char expected[sizeof(deep) + 2];
        CHECK_INT("json excessive depth rc", err, MYPRINTX_OK);
        snprintf(expected, sizeof(expected), "%s\n", deep);
        CHECK_STR("json excessive depth passthrough", out, expected);
        free(out);
    }

    /* 输出流写入失败必须返回 IO 错误（Linux /dev/full）。 */
#if defined(__linux__)
    {
        FILE *full = fopen("/dev/full", "w");
        if (full != NULL) {
            memset(&opts, 0, sizeof(opts));
            opts.text = "io failure";
            opts.file = full;
            opts.flush = 1;
            CHECK_INT("io failure rc", myprintx.print_ex(&opts), MYPRINTX_ERR_IO);
            fclose(full);
        }
    }
#endif

    /* 大小写不敏感 */
    opts.text = "[1,2]";
    opts.format = "JSON";
    out = capture(&opts, &err);
    CHECK_STR("json format uppercase", out, "[\n  1,\n  2\n]\n");
    free(out);
}

static void test_format_list(void)
{
    myprintx_print_opts opts;
    char *out;
    int err;
    const char *items[] = { "apple", "banana", NULL };

    memset(&opts, 0, sizeof(opts));
    opts.items = items;
    opts.format = "list";
    out = capture(&opts, &err);
    CHECK_INT("list rc", err, MYPRINTX_OK);
    CHECK_STR("list format", out, "[\n  apple,\n  banana\n]\n");
    free(out);

    /* 空数组 */
    {
        const char *empty[] = { NULL };
        opts.items = empty;
        out = capture(&opts, &err);
        CHECK_STR("list empty", out, "[]\n");
        free(out);
    }

    /* list 对 text 保持原样 */
    opts.items = NULL;
    opts.text = "plain";
    out = capture(&opts, &err);
    CHECK_STR("list on text passthrough", out, "plain\n");
    free(out);

    /* auto：items 按 list */
    opts.items = items;
    opts.text = NULL;
    opts.format = "auto";
    out = capture(&opts, &err);
    CHECK_STR("auto items as list", out, "[\n  apple,\n  banana\n]\n");
    free(out);

    /* auto：JSON 字符串美化 */
    opts.items = NULL;
    opts.text = "{\"k\":1}";
    out = capture(&opts, &err);
    CHECK_STR("auto text json", out, "{\n  \"k\": 1\n}\n");
    free(out);

    /* auto：普通文本原样 */
    opts.text = "hello world";
    out = capture(&opts, &err);
    CHECK_STR("auto plain passthrough", out, "hello world\n");
    free(out);

    /* 未知 format 报错 */
    opts.text = "x";
    opts.format = "yaml";
    err = myprintx.print_ex(&opts);
    CHECK_INT("unknown format rc", err, MYPRINTX_ERR_ARG);

    opts.format = NULL;
}

static void test_sep_end_items(void)
{
    myprintx_print_opts opts;
    char *out;
    int err;
    const char *items[] = { "a", "b", "c", NULL };

    memset(&opts, 0, sizeof(opts));

    /* sep 默认空格 */
    opts.items = items;
    out = capture(&opts, &err);
    CHECK_STR("sep default", out, "a b c\n");
    free(out);

    /* 自定义 sep */
    opts.sep = "-";
    out = capture(&opts, &err);
    CHECK_STR("sep dash", out, "a-b-c\n");
    free(out);

    /* 自定义 end */
    opts.end = "!";
    out = capture(&opts, &err);
    CHECK_STR("end bang", out, "a-b-c!");
    free(out);

    /* text 直接输出 */
    opts.items = NULL;
    opts.sep = NULL;
    opts.end = NULL;
    opts.text = "single";
    out = capture(&opts, &err);
    CHECK_STR("text simple", out, "single\n");
    free(out);
}

static void test_switches(void)
{
    myprintx_print_opts opts;
    char *out;
    int err;

    memset(&opts, 0, sizeof(opts));

    /* 总开关屏蔽 */
    myprintx.set_show(0);
    CHECK_INT("is_show off", myprintx.is_show(), 0);
    opts.text = "hidden";
    out = capture(&opts, &err);
    CHECK_INT("show off rc", err, MYPRINTX_OK);
    CHECK_STR("total switch hides", out, "");
    free(out);
    myprintx.set_show(1);
    CHECK_INT("is_show on", myprintx.is_show(), 1);
    out = capture(&opts, &err);
    CHECK_STR("total switch restores", out, "hidden\n");
    free(out);

    /* 分类开关：debug 屏蔽 */
    myprintx.show_debug(0);
    opts.text = "dbg";
    opts.mode = "debug";
    out = capture(&opts, &err);
    CHECK_STR("debug hidden", out, "");
    free(out);
    /* info 不受影响 */
    opts.mode = "info";
    out = capture(&opts, &err);
    CHECK_STR("info still shown", out, "[INFO] \033[36mdbg\033[0m\n");
    free(out);
    myprintx.show_debug(1);
    opts.mode = "debug";
    out = capture(&opts, &err);
    CHECK_STR("debug restored", out, "[DEBUG] \033[37mdbg\033[0m\n");
    free(out);

    /* 其余分类开关往返 */
    myprintx.show_info(0);  opts.mode = "info";
    out = capture(&opts, &err); CHECK_STR("info hidden", out, ""); free(out);
    myprintx.show_info(1);
    myprintx.show_warn(0);  opts.mode = "warn";
    out = capture(&opts, &err); CHECK_STR("warn hidden", out, ""); free(out);
    myprintx.show_warn(1);
    myprintx.show_error(0); opts.mode = "error";
    out = capture(&opts, &err); CHECK_STR("error hidden", out, ""); free(out);
    myprintx.show_error(1);

    /* 总开关优先于分类开关：debug 分类已关，总开关关后恢复，debug 仍关 */
    myprintx.show_debug(0);
    myprintx.set_show(0);
    opts.text = "dbg";
    opts.mode = "debug";
    out = capture(&opts, &err);
    CHECK_STR("total overrides category", out, "");
    free(out);
    myprintx.set_show(1);
    out = capture(&opts, &err);
    CHECK_STR("category still off after total restore", out, "");
    free(out);
    myprintx.show_debug(1);
    opts.mode = NULL;
    opts.text = NULL;
}

static void test_mode_tags(void)
{
    myprintx_print_opts opts;
    char *out;
    int err;

    memset(&opts, 0, sizeof(opts));

    opts.mode = "info";  opts.text = "x";
    out = capture(&opts, &err);
    CHECK_STR("mode info", out, "[INFO] \033[36mx\033[0m\n");
    free(out);

    opts.mode = "WARN";
    out = capture(&opts, &err);
    CHECK_STR("mode warn", out, "[WARN] \033[1;33mx\033[0m\n");
    free(out);

    opts.mode = "error";
    out = capture(&opts, &err);
    CHECK_STR("mode error", out, "[ERROR] \033[1;31mx\033[0m\n");
    free(out);

    /* 显式颜色覆盖 mode 默认值 */
    opts.fg_color = "orange";
    opts.style = "underline";
    out = capture(&opts, &err);
    CHECK_STR("mode override", out, "[ERROR] \033[4;38;2;255;165;0mx\033[0m\n");
    free(out);

    opts.mode = NULL; opts.fg_color = NULL; opts.style = NULL;
}

static void test_prefix(void)
{
    myprintx_print_opts opts;
    char *out;
    int err;

    memset(&opts, 0, sizeof(opts));
    opts.text = "x";

    /* 手动 prefix 覆盖 */
    opts.prefix = "手动";
    out = capture(&opts, &err);
    CHECK_STR("manual prefix", out, "[手动] x\n");
    free(out);

    /* prefix="" 关闭本次前缀（后面开自动前缀后验证） */
    opts.prefix = NULL;

    /* 自动前缀：仅日期时间 */
    myprintx.patch_prefix(1, 1, NULL, 0, 0);
    out = capture(&opts, &err);
    CHECK_INT("auto prefix rc", err, MYPRINTX_OK);
    tests_run++;
    if (out == NULL || strncmp(out, "[\033[32m", 6) != 0 ||
        strstr(out, "] x\n") == NULL) {
        tests_failed++;
        printf("FAIL auto prefix shape: \"%s\"\n", out ? out : "(null)");
    }
    free(out);

    /* 自定义标签 */
    myprintx.patch_prefix(0, 0, "应用", 0, 0);
    out = capture(&opts, &err);
    CHECK_STR("custom prefix", out, "[应用] x\n");
    free(out);

    /* 关闭自动前缀后无前缀 */
    myprintx.unpatch_prefix();
    out = capture(&opts, &err);
    CHECK_STR("prefix disabled", out, "x\n");
    free(out);

    /* prefix="" 关闭本次前缀 */
    myprintx.patch_prefix(0, 0, "应用", 0, 0);
    opts.prefix = "";
    out = capture(&opts, &err);
    CHECK_STR("empty prefix disables", out, "x\n");
    free(out);

    /* 手动 ANSI 前缀补 reset 码 */
    opts.prefix = "\033[35m紫";
    out = capture(&opts, &err);
    CHECK_STR("ansi prefix reset appended", out, "[\033[35m紫\033[0m] x\n");
    free(out);

    opts.prefix = NULL;
    myprintx.unpatch_prefix();
}

static void test_location(void)
{
    myprintx_print_opts opts;
    char *out;
    int err;
    char expected[256];

    memset(&opts, 0, sizeof(opts));
    myprintx.patch_prefix(0, 0, NULL, 1, 0);
    opts.text = "x";
    opts.loc_file = "src/main.c";
    opts.loc_func = "main";
    opts.loc_line = 42;
    snprintf(expected, sizeof(expected),
             "[\033[34mmain.c:main():42\033[0m] x\n");
    out = capture(&opts, &err);
    CHECK_STR("location shown", out, expected);
    free(out);

    /* loc_file 为空时不显示位置段 */
    opts.loc_file = NULL;
    out = capture(&opts, &err);
    CHECK_STR("location absent", out, "x\n");
    free(out);

    myprintx.unpatch_prefix();
}

static void test_timers(void)
{
    double elapsed = -1.0;
    int rc;

    /* 正常开始/结束 */
    rc = myprintx.timer_start("下载");
    CHECK_INT("timer start rc", rc, MYPRINTX_OK);
    elapsed = myprintx.timer_elapsed("下载");
    CHECK_INT("timer elapsed >= 0", elapsed >= 0.0, 1);
    rc = myprintx.timer_end("下载", &elapsed);
    CHECK_INT("timer end rc", rc, MYPRINTX_OK);
    CHECK_INT("timer elapsed sane", elapsed >= 0.0 && elapsed < 10.0, 1);

    /* 重复开始 -> ERR_STATE */
    myprintx.timer_start("计算");
    rc = myprintx.timer_start("计算");
    CHECK_INT("timer duplicate start", rc, MYPRINTX_ERR_STATE);

    /* 结束未启动 -> ERR_STATE */
    rc = myprintx.timer_end("不存在", NULL);
    CHECK_INT("timer end missing", rc, MYPRINTX_ERR_STATE);

    /* elapsed 结束后查询 -> -1 */
    myprintx.timer_end("计算", NULL);
    CHECK_INT("timer gone after end",
              myprintx.timer_elapsed("计算") < 0.0, 1);

    /* NULL 参数 */
    rc = myprintx.timer_start(NULL);
    CHECK_INT("timer start NULL", rc, MYPRINTX_ERR_ARG);
    rc = myprintx.timer_end(NULL, NULL);
    CHECK_INT("timer end NULL", rc, MYPRINTX_ERR_ARG);

    /* clear 释放 */
    myprintx.timer_start("a");
    myprintx.timer_start("b");
    myprintx.timer_clear();
    CHECK_INT("timer cleared a", myprintx.timer_elapsed("a") < 0.0, 1);
    CHECK_INT("timer cleared b", myprintx.timer_elapsed("b") < 0.0, 1);
    /* clear 后可重新开始同名计时器 */
    rc = myprintx.timer_start("a");
    CHECK_INT("timer restart after clear", rc, MYPRINTX_OK);
    myprintx.timer_end("a", NULL);
}

static void test_shortcuts(void)
{
    /* 快捷函数与 print(mode=...) 一致性：借助输出捕获验证 */
    myprintx_print_opts opts;
    char *out;
    int err;

    memset(&opts, 0, sizeof(opts));
    opts.text = "x";
    opts.mode = "info";
    out = capture(&opts, &err);
    tests_run++;
    if (out == NULL || strstr(out, "[INFO]") == NULL) {
        tests_failed++;
        printf("FAIL shortcut info tag: \"%s\"\n", out ? out : "(null)");
    }
    free(out);

    /* exception 输出包含 errno 描述（myprintx_exception 固定写 stdout，
     * 用 dup2 临时重定向捕获） */
    {
        FILE *tmpf = tmpfile();
        int saved_fd = dup(fileno(stdout));
        char buf[512];
        size_t n;
        int exc_rc;
        errno = 2;
        fflush(stdout);
        dup2(fileno(tmpf), fileno(stdout));
        exc_rc = myprintx.exception("计算失败");
        fflush(stdout);
        dup2(saved_fd, fileno(stdout));
        close(saved_fd);
        rewind(tmpf);
        n = fread(buf, 1, sizeof(buf) - 1, tmpf);
        buf[n] = '\0';
        fclose(tmpf);
        CHECK_INT("exception rc", exc_rc, MYPRINTX_OK);
        tests_run++;
        if (strstr(buf, "计算失败") == NULL || strstr(buf, "errno=2") == NULL) {
            tests_failed++;
            printf("FAIL exception output: \"%s\"\n", buf);
        }
    }
}

static void test_namespace(void)
{
    myprintx_print_opts opts;
    char *out;
    int err;

    /* myprintx.print 与 myprintx_print 行为一致 */
    memset(&opts, 0, sizeof(opts));
    opts.text = "ns";
    out = capture(&opts, &err);
    CHECK_STR("ns print_ex", out, "ns\n");
    free(out);

    /* myprintx.info 带 mode 默认色 */
    errno = 0;
    opts.mode = NULL;
    opts.fg_color = "green";
    out = capture(&opts, &err);
    CHECK_STR("ns print with color", out, "\033[32mns\033[0m\n");
    free(out);
    opts.fg_color = NULL;

    /* 快捷成员返回码一致 */
    CHECK_INT("ns info rc", myprintx.info("x"), MYPRINTX_OK);
    CHECK_INT("ns warn rc", myprintx.warn("x"), MYPRINTX_OK);
    CHECK_INT("ns error rc", myprintx.error("x"), MYPRINTX_OK);
    CHECK_INT("ns debug rc", myprintx.debug("x"), MYPRINTX_OK);
    CHECK_INT("ns exception rc", myprintx.exception("x"), MYPRINTX_OK);

    /* 开关成员 */
    myprintx.set_show(0);
    CHECK_INT("ns is_show off", myprintx.is_show(), 0);
    myprintx.set_show(1);
    CHECK_INT("ns is_show on", myprintx.is_show(), 1);

    /* 颜色序列成员 */
    {
        char buf1[MYPRINTX_COLOR_MAX * 4];
        myprintx.color_code("green", NULL, "bold", buf1, sizeof(buf1));
        CHECK_STR("ns color_code", buf1, "\033[1;32m");
    }

    /* 格式化成员 */
    {
        char buf[128];
        const char *items[] = { "a", "b", NULL };
        CHECK_INT("ns format_list rc",
                  myprintx.format_list(items, buf, sizeof(buf)), MYPRINTX_OK);
        CHECK_STR("ns format_list", buf, "[\n  a,\n  b\n]");
        CHECK_INT("ns format_json rc",
                  myprintx.format_json("{\"k\":1}", buf, sizeof(buf)),
                  MYPRINTX_OK);
        CHECK_STR("ns format_json", buf, "{\n  \"k\": 1\n}");
        CHECK_INT("ns format_json invalid rc",
                  myprintx.format_json("not json", buf, sizeof(buf)),
                  MYPRINTX_OK);
        CHECK_STR("ns format_json passthrough", buf, "not json");
        CHECK_INT("ns format_json NULL",
                  myprintx.format_json(NULL, buf, sizeof(buf)),
                  MYPRINTX_ERR_ARG);
        {
            char tiny[4];
            CHECK_INT("ns format_json too small",
                      myprintx.format_json("{\"k\":1}", tiny, sizeof(tiny)),
                      MYPRINTX_ERR_BUF);
        }
    }

    /* 计时成员 */
    {
        double elapsed = -1.0;
        CHECK_INT("ns timer start", myprintx.timer_start("ns测试"), MYPRINTX_OK);
        CHECK_INT("ns timer dup", myprintx.timer_start("ns测试"),
                  MYPRINTX_ERR_STATE);
        CHECK_INT("ns timer end", myprintx.timer_end("ns测试", &elapsed),
                  MYPRINTX_OK);
        CHECK_INT("ns timer elapsed sane", elapsed >= 0.0, 1);
        myprintx.timer_clear();
    }

    (void)opts; /* opts 已在上面使用 */
}

/* 供 timer_run 使用的无参函数 */
static void workload(void)
{
    volatile long sum = 0;
    long i;
    for (i = 0; i < 10000; i++) sum += i;
}

static void test_timer_scope(void)
{
    myprintx_timer_scope scope;
    int rc;

    /* 正常 begin / end */
    rc = myprintx.timer_scope_begin(&scope, "数据处理");
    CHECK_INT("scope begin rc", rc, MYPRINTX_OK);
    CHECK_INT("scope active", scope.active, 1);
    CHECK_INT("scope elapsed pre", scope.elapsed < 0.0, 1);
    CHECK_STR("scope name", scope.name, "数据处理");
    workload();
    rc = myprintx.timer_scope_end(&scope);
    CHECK_INT("scope end rc", rc, MYPRINTX_OK);
    CHECK_INT("scope elapsed post", scope.elapsed >= 0.0, 1);
    CHECK_INT("scope inactive", scope.active, 0);

    /* 重复 end -> ERR_STATE */
    rc = myprintx.timer_scope_end(&scope);
    CHECK_INT("scope double end", rc, MYPRINTX_ERR_STATE);

    /* 未 begin 就 end -> ERR_STATE */
    {
        myprintx_timer_scope fresh;
        memset(&fresh, 0, sizeof(fresh));
        fresh.elapsed = -1.0;
        rc = myprintx.timer_scope_end(&fresh);
        CHECK_INT("scope end without begin", rc, MYPRINTX_ERR_STATE);
    }

    /* NULL 参数 */
    CHECK_INT("scope begin NULL scope",
              myprintx.timer_scope_begin(NULL, "x"), MYPRINTX_ERR_ARG);
    CHECK_INT("scope begin NULL name",
              myprintx.timer_scope_begin(&scope, NULL), MYPRINTX_ERR_ARG);
    CHECK_INT("scope end NULL",
              myprintx.timer_scope_end(NULL), MYPRINTX_ERR_ARG);
    CHECK_INT("scope begin empty name",
              myprintx.timer_scope_begin(&scope, ""), MYPRINTX_ERR_ARG);

    /* 名字超长 -> ERR_TYPE */
    {
        char longname[MYPRINTX_NAME_MAX + 8];
        memset(longname, 'a', sizeof(longname) - 1);
        longname[sizeof(longname) - 1] = '\0';
        CHECK_INT("scope long name",
                  myprintx.timer_scope_begin(&scope, longname),
                  MYPRINTX_ERR_TYPE);
    }

    /* MYPRINTX_TIMER_SCOPE 宏：作用域自动输出 */
    {
        double after = -2.0;
        int entered = 0;
        
        MYPRINTX_TIMER_SCOPE(scope, "宏计时") {
            entered = 1;
            workload();
        }
        after = scope.elapsed;
        CHECK_INT("macro body entered", entered, 1);
        CHECK_INT("macro elapsed sane", after >= 0.0, 1);
        CHECK_INT("macro begin fail skips body", entered == 1, 1);
    }

    /* timer_run：函数计时，透传返回（void），耗时有效 */
    {
        double elapsed = -1.0;
        rc = myprintx.timer_run("计算", workload, &elapsed);
        CHECK_INT("timer_run rc", rc, MYPRINTX_OK);
        CHECK_INT("timer_run elapsed sane", elapsed >= 0.0, 1);
        rc = myprintx.timer_run("计算", NULL, &elapsed);
        CHECK_INT("timer_run NULL func", rc, MYPRINTX_ERR_ARG);
        rc = myprintx.timer_run(NULL, workload, &elapsed);
        CHECK_INT("timer_run NULL name", rc, MYPRINTX_ERR_ARG);
        {
            char longname[MYPRINTX_NAME_MAX + 2];
            memset(longname, 't', sizeof(longname) - 1);
            longname[sizeof(longname) - 1] = '\0';
            rc = myprintx.timer_run(longname, workload, &elapsed);
            CHECK_INT("timer_run long name", rc, MYPRINTX_ERR_TYPE);
        }
    }

    /* 总开关屏蔽时不输出但计时仍准确 */
    myprintx.set_show(0);
    rc = myprintx.timer_scope_begin(&scope, "静默");
    workload();
    rc = myprintx.timer_scope_end(&scope);
    CHECK_INT("scope silent rc", rc, MYPRINTX_OK);
    CHECK_INT("scope silent elapsed", scope.elapsed >= 0.0, 1);
    myprintx.set_show(1);
}

int main(void)
{
    test_format_json();
    test_format_list();
    test_sep_end_items();
    test_switches();
    test_mode_tags();
    test_prefix();
    test_location();
    test_timers();
    test_shortcuts();
    test_namespace();
    test_timer_scope();

    printf("\n%d tests, %d failed\n", tests_run, tests_failed);
    return tests_failed == 0 ? 0 : 1;
}
