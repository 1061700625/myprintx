/*
 * myprintx C 版本 —— 颜色部分测试（独立于库，不参与库编译）
 *
 * 编译运行（直接链接源文件）：
 *   gcc -Ic -Wall -Wextra -std=c99 tests/test_myprintx_color.c c/myprintx.c -o /tmp/test_color && /tmp/test_color
 *
 * 或链接已编译的共享库：
 *   gcc -Ic tests/test_myprintx_color.c -Lc -lmyprintx -o /tmp/test_color && /tmp/test_color
 */

#include <stdio.h>
#include <string.h>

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

/* 参数顺序：fg, bg, style, expected 序列 */
static void test_code(const char *fg, const char *bg, const char *style,
                      const char *expected, const char *desc)
{
    char buf[MYPRINTX_COLOR_MAX * 4];
    int rc = myprintx.color_code(fg, bg, style, buf, sizeof(buf));
    if (rc != MYPRINTX_OK) {
        tests_run++;
        tests_failed++;
        printf("FAIL %s\n  color_code returned %d, expected OK\n", desc, rc);
        return;
    }
    CHECK_STR(desc, buf, expected);
}

static void test_basic_colors(void)
{
    test_code("black", NULL, NULL, "\033[30m", "black");
    test_code("red",   NULL, NULL, "\033[31m", "red");
    test_code("green", NULL, NULL, "\033[32m", "green");
    test_code("yellow",NULL, NULL, "\033[33m", "yellow");
    test_code("blue",  NULL, NULL, "\033[34m", "blue");
    test_code("purple",NULL, NULL, "\033[35m", "purple");
    test_code("magenta",NULL,NULL, "\033[35m", "magenta == purple");
    test_code("cyan",  NULL, NULL, "\033[36m", "cyan");
    test_code("white", NULL, NULL, "\033[37m", "white");

    /* 大小写不敏感 */
    test_code("RED",   NULL, NULL, "\033[31m", "RED uppercase");
    test_code("Green", NULL, NULL, "\033[32m", "Green mixed case");

    /* 未知颜色名被忽略 -> 空序列 */
    test_code("notacolor", NULL, NULL, "", "unknown name ignored");
}

static void test_background(void)
{
    test_code(NULL, "red",   NULL, "\033[41m", "bg via bg param");
    test_code("bg_red", NULL, NULL, "\033[41m", "bg_ prefix legacy");
    test_code(NULL, "bg_red",NULL, "\033[41m", "bg_ prefix in bg param");
    test_code(NULL, "white", NULL, "\033[47m", "white bg");
}

static void test_extended_named(void)
{
    test_code("orange", NULL, NULL, "\033[38;2;255;165;0m",  "orange");
    test_code("pink",   NULL, NULL, "\033[38;2;255;192;203m","pink");
    test_code("gray",   NULL, NULL, "\033[38;2;128;128;128m","gray");
    test_code("grey",   NULL, NULL, "\033[38;2;128;128;128m","grey == gray");
    test_code("navy",   NULL, NULL, "\033[38;2;0;0;128m",    "navy");
    test_code("indigo", NULL, NULL, "\033[38;2;75;0;130m",   "indigo");

    /* 扩展色背景 */
    test_code(NULL, "orange", NULL, "\033[48;2;255;165;0m", "orange bg");
    test_code("bg_orange", NULL, NULL, "\033[48;2;255;165;0m", "bg_orange legacy");
}

static void test_hex(void)
{
    test_code("#FF8800", NULL, NULL, "\033[38;2;255;136;0m", "hex fg");
    test_code("#ff8800", NULL, NULL, "\033[38;2;255;136;0m", "hex lowercase");
    test_code("#101F30", NULL, NULL, "\033[38;2;16;31;48m",  "hex mixed");
    test_code(NULL, "#101F30", NULL, "\033[48;2;16;31;48m",  "hex bg");
    test_code("bg_#101F30", NULL, NULL, "\033[48;2;16;31;48m", "bg_ hex legacy");
}

static void test_styles(void)
{
    test_code(NULL, NULL, "bold",      "\033[1m", "bold");
    test_code(NULL, NULL, "italic",    "\033[3m", "italic");
    test_code(NULL, NULL, "underline", "\033[4m", "underline");
    test_code(NULL, NULL, "BOLD",      "\033[1m", "BOLD uppercase");
    test_code(NULL, NULL, "unknown_style", "", "unknown style ignored");

    /* 组合：style -> fg -> bg 顺序与 Python 版一致 */
    test_code("green", "red", "bold",
              "\033[1;32;41m", "style + fg + bg");
    test_code("#FF8800", "#101F30", "underline",
              "\033[4;38;2;255;136;0;48;2;16;31;48m", "style + hex fg + hex bg");
}

static void test_error_semantics(void)
{
    char buf[MYPRINTX_COLOR_MAX * 4];

    /* 非法 hex -> ERR_VALUE（对应 Python ValueError） */
    CHECK_INT("hex too short",
              myprintx.color_code("#FF88", NULL, NULL, buf, sizeof(buf)),
              MYPRINTX_ERR_VALUE);
    CHECK_INT("hex too long",
              myprintx.color_code("#FF88000", NULL, NULL, buf, sizeof(buf)),
              MYPRINTX_ERR_VALUE);
    CHECK_INT("hex bad char",
              myprintx.color_code("#GG8800", NULL, NULL, buf, sizeof(buf)),
              MYPRINTX_ERR_VALUE);
    CHECK_INT("hex no hash",
              myprintx.color_code("FF8800", NULL, NULL, buf, sizeof(buf)),
              MYPRINTX_OK); /* 当作未知颜色名忽略 */

    /* 失败时 buf 被清空 */
    myprintx.color_code("#GG8800", NULL, NULL, buf, sizeof(buf));
    CHECK_STR("buf cleared on error", buf, "");

    /* buf 不足 -> ERR_BUF */
    {
        char small[4];
        CHECK_INT("small buf",
                  myprintx.color_code("green", NULL, NULL, small, sizeof(small)),
                  MYPRINTX_ERR_BUF);
        CHECK_INT("NULL buf",
                  myprintx.color_code("green", NULL, NULL, NULL, 64),
                  MYPRINTX_ERR_BUF);
        CHECK_INT("zero size",
                  myprintx.color_code("green", NULL, NULL, small, 0),
                  MYPRINTX_ERR_BUF);
    }

    /* NULL / 空串颜色 -> 空序列 */
    CHECK_INT("NULL colors",
              myprintx.color_code(NULL, NULL, NULL, buf, sizeof(buf)),
              MYPRINTX_OK);
    CHECK_STR("NULL colors empty", buf, "");
    myprintx.color_code("", NULL, NULL, buf, sizeof(buf));
    CHECK_STR("empty string color", buf, "");

    /* 空白颜色被忽略并去空白 */
    myprintx.color_code("  green  ", NULL, NULL, buf, sizeof(buf));
    CHECK_STR("whitespace trimmed", buf, "\033[32m");
}

static void test_print_return_codes(void)
{
    /* 这些仅验证返回码与错误路径，视觉验证看 demo.c */
    CHECK_INT("print NULL text",
              myprintx.print(NULL, NULL, "green", NULL, NULL),
              MYPRINTX_ERR_ARG);
    CHECK_INT("print unknown mode",
              myprintx.print("x", "verbose", NULL, NULL, NULL),
              MYPRINTX_ERR_ARG);
    CHECK_INT("print bad hex",
              myprintx.print("x", NULL, "#123", NULL, NULL),
              MYPRINTX_ERR_VALUE);
    CHECK_INT("print ok no color",
              myprintx.print("x", NULL, NULL, NULL, NULL),
              MYPRINTX_OK);
    CHECK_INT("print ok color",
              myprintx.print("x", NULL, "green", NULL, "bold"),
              MYPRINTX_OK);
    CHECK_INT("print ok mode",
              myprintx.print("x", "info", NULL, NULL, NULL),
              MYPRINTX_OK);
    CHECK_INT("print rgb out of range",
              myprintx.print_rgb("x", NULL, 300, 0, 0),
              MYPRINTX_ERR_VALUE);
    CHECK_INT("print rgb negative",
              myprintx.print_rgb("x", NULL, -1, 0, 0),
              MYPRINTX_ERR_VALUE);
    CHECK_INT("print rgb ok",
              myprintx.print_rgb("x", NULL, 255, 136, 0),
              MYPRINTX_OK);
    CHECK_INT("print rgb bg ok",
              myprintx.print_rgb_bg("x", NULL, 16, 32, 48),
              MYPRINTX_OK);
    CHECK_INT("print rgb2 ok",
              myprintx.print_rgb2("x", NULL, 255, 255, 255, 16, 32, 48),
              MYPRINTX_OK);
    CHECK_INT("print rgb2 bad bg",
              myprintx.print_rgb2("x", NULL, 255, 255, 255, 256, 0, 0),
              MYPRINTX_ERR_VALUE);
}

int main(void)
{
    test_basic_colors();
    test_background();
    test_extended_named();
    test_hex();
    test_styles();
    test_error_semantics();
    test_print_return_codes();

    printf("\n%d tests, %d failed\n", tests_run, tests_failed);
    return tests_failed == 0 ? 0 : 1;
}
