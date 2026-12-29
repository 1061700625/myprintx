/*
 * myprintx —— C 语言版本实现（与 myprintx.h 配套）
 */

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "myprintx.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <time.h>
#include <errno.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/time.h>
#include <unistd.h> /* getpid */
#endif

#define ANSI_PREFIX "\033["
#define ANSI_RESET  "\033[0m"

/* ---------- 命名空间成员的前向声明（实现均为 static，仅导出 myprintx 实例） ---------- */

static int myprintx_print(const char *text, const char *mode,
                          const char *fg, const char *bg, const char *style);
static int myprintx_print_ex(const myprintx_print_opts *opts);
static int myprintx_print_fg(const char *text, const char *mode,
                             const char *fg, const char *style);
static int myprintx_print_hex_fg(const char *text, const char *mode,
                                 const char *hex);
static int myprintx_print_rgb(const char *text, const char *mode,
                              int r, int g, int b);
static int myprintx_print_rgb_bg(const char *text, const char *mode,
                                 int r, int g, int b);
static int myprintx_print_rgb2(const char *text, const char *mode,
                               int fr, int fgc, int fb,
                               int br, int bgc, int bb);
static int myprintx_info(const char *text);
static int myprintx_warn(const char *text);
static int myprintx_error(const char *text);
static int myprintx_exception(const char *text);
static int myprintx_debug(const char *text);
static int myprintx_patch_prefix(int show_date, int show_time,
                                 const char *custom_prefix,
                                 int show_location, int show_pid);
static void myprintx_unpatch_prefix(void);
static void myprintx_set_show(int enable);
static int myprintx_is_show(void);
static void myprintx_show_debug(int enable);
static void myprintx_show_info(int enable);
static void myprintx_show_warn(int enable);
static void myprintx_show_error(int enable);
static int myprintx_timer_start(const char *name);
static int myprintx_timer_end(const char *name, double *elapsed_out);
static double myprintx_timer_elapsed(const char *name);
static void myprintx_timer_clear(void);
static int timer_report(const char *name, double elapsed);
static int myprintx_timer_scope_begin(myprintx_timer_scope *scope,
                                      const char *name);
static int myprintx_timer_scope_end(myprintx_timer_scope *scope);
static int myprintx_timer_run(const char *name, void (*function)(void),
                              double *elapsed_out);
static int myprintx_format_json(const char *json, char *out, size_t size);
static int myprintx_format_list(const char *const *items, char *out, size_t size);
static int myprintx_color_code(const char *fg, const char *bg, const char *style,
                               char *buf, size_t size);

/* ---------- 内部数据 ---------- */

typedef struct {
    const char *name;
    int code;              /* ANSI 基础色 30-37 */
} ansi_color_entry;

typedef struct {
    const char *name;
    int rgb[3];
} named_rgb_entry;

typedef struct {
    const char *name;      /* 对应 tag 见 MODE_TAGS */
    const char *fg;        /* 默认前景色，NULL 表示无 */
    const char *style;     /* 默认样式，NULL 表示无 */
} mode_entry;

typedef struct myprintx_timer_node {
    char name[MYPRINTX_NAME_MAX];
    double start;
    struct myprintx_timer_node *next;
} timer_node;

static const ansi_color_entry ANSI_COLORS[] = {
    { "black",   30 },
    { "red",     31 },
    { "green",   32 },
    { "yellow",  33 },
    { "blue",    34 },
    { "purple",  35 },
    { "magenta", 35 },
    { "cyan",    36 },
    { "white",   37 },
};

static const named_rgb_entry NAMED_RGB_COLORS[] = {
    { "orange", { 255, 165,   0 } },
    { "pink",   { 255, 192, 203 } },
    { "gray",   { 128, 128, 128 } },
    { "grey",   { 128, 128, 128 } },
    { "brown",  { 165,  42,  42 } },
    { "lime",   {   0, 255,   0 } },
    { "teal",   {   0, 128, 128 } },
    { "navy",   {   0,   0, 128 } },
    { "gold",   { 255, 215,   0 } },
    { "violet", { 238, 130, 238 } },
    { "indigo", {  75,   0, 130 } },
};

/* 顺序与 MODE_TAGS 一一对应 */
static const mode_entry MODES[] = {
    { "info",  "cyan",   NULL     },
    { "warn",  "yellow", "bold"   },
    { "error", "red",    "bold"   },
    { "debug", "white",  NULL     },
};

static const char *MODE_TAGS[] = {
    "[INFO]", "[WARN]", "[ERROR]", "[DEBUG]"
};

/* ---------- 全局状态（对应 Python builtins.__print_*__，非线程安全） ---------- */

typedef struct {
    int show;              /* 总开关 */
    int show_debug;
    int show_info;
    int show_warn;
    int show_error;

    int prefix_enabled;
    int show_date;
    int show_time;
    char custom_prefix[MYPRINTX_NAME_MAX];
    int has_custom_prefix;
    int show_location;
    int show_pid;          /* 1 显示 / 0 不显示 / -1 自动（当前等同 0） */

    timer_node *timers;
} myprintx_state;

static myprintx_state G = {
    1, 1, 1, 1, 1,         /* show 与各分类开关默认开启 */
    0, 0, 0, "", 0, 0, 0,  /* 前缀默认关闭 */
    NULL                   /* timers */
};

/* ---------- 内部工具 ---------- */

/* 不区分大小写比较，相等返回 1 */
static int ieq(const char *a, const char *b)
{
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

/* ASCII 十六进制字符转数值，非法返回 -1 */
static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* 追加字符串到缓冲区，返回 0 成功，-1 缓冲区不足 */
static int buf_append(char *buf, size_t size, size_t *used, const char *src)
{
    size_t len;
    if (buf == NULL || used == NULL || src == NULL || *used >= size) {
        return -1;
    }
    len = strlen(src);
    if (len > size - *used - 1) {
        return -1;
    }
    memcpy(buf + *used, src, len);
    *used += len;
    buf[*used] = '\0';
    return 0;
}

/* 追加单个字符到缓冲区，返回 0 成功，-1 缓冲区不足 */
static int buf_append_char(char *buf, size_t size, size_t *used, char c)
{
    char tmp[2];
    tmp[0] = c;
    tmp[1] = '\0';
    return buf_append(buf, size, used, tmp);
}

/* 追加十进制整数到缓冲区，返回 0 成功，-1 缓冲区不足 */
static int buf_append_int(char *buf, size_t size, size_t *used, long value)
{
    char tmp[24]; /* 足够存放 64 位有符号整数 */
    snprintf(tmp, sizeof(tmp), "%ld", value);
    return buf_append(buf, size, used, tmp);
}

/* ---------- 颜色解析 ---------- */

/*
 * 解析颜色字符串并把 ANSI 参数追加到 params（形如 "38;2;r;g;b" 或 "32"），
 * 非首个参数前自动补 ';' 分隔。
 * background : 0 前景 / 1 背景
 * 返回 MYPRINTX_OK / MYPRINTX_ERR_VALUE / MYPRINTX_ERR_TYPE / MYPRINTX_ERR_BUF。
 * 颜色为 NULL、空串或未知名字 -> 不追加任何内容（MYPRINTX_OK）。
 */
static int parse_color(const char *color, int background,
                       char *params, size_t psize, size_t *pused)
{
    char name[MYPRINTX_COLOR_MAX];
    int use_background = background;
    size_t i;
    size_t count;
    size_t len;
    int channel;
    int rgb[3];
    int matched = 0;

    if (color == NULL) {
        return MYPRINTX_OK;
    }

    /* 去除前后空白并复制小写副本，统一处理 */
    while (*color == ' ' || *color == '\t') color++;
    len = strlen(color);
    while (len > 0 && (color[len - 1] == ' ' || color[len - 1] == '\t')) {
        len--;
    }
    if (len == 0) {
        return MYPRINTX_OK;
    }
    if (len >= sizeof(name)) {
        return MYPRINTX_ERR_TYPE;
    }
    for (i = 0; i < len; i++) {
        name[i] = (char)tolower((unsigned char)color[i]);
    }
    name[len] = '\0';

    /* "bg_" 前缀表示背景色（旧写法兼容） */
    if (name[0] == 'b' && name[1] == 'g' && name[2] == '_') {
        use_background = 1;
        memmove(name, name + 3, len - 2); /* 移动剩余内容含 '\0' */
    }

    channel = use_background ? 48 : 38;

    /* 基础 ANSI 色 */
    count = sizeof(ANSI_COLORS) / sizeof(ANSI_COLORS[0]);
    for (i = 0; i < count; i++) {
        if (ieq(name, ANSI_COLORS[i].name)) {
            char tmp[12];
            snprintf(tmp, sizeof(tmp), "%d",
                     ANSI_COLORS[i].code + (use_background ? 10 : 0));
            if (*pused > 0 && buf_append(params, psize, pused, ";") != 0) {
                return MYPRINTX_ERR_BUF;
            }
            if (buf_append(params, psize, pused, tmp) != 0) {
                return MYPRINTX_ERR_BUF;
            }
            return MYPRINTX_OK;
        }
    }

    /* 十六进制 "#RRGGBB" */
    if (name[0] == '#') {
        int idx;
        if (strlen(name) != 7) {
            return MYPRINTX_ERR_VALUE;
        }
        for (idx = 0; idx < 3; idx++) {
            int hi = hex_val(name[1 + idx * 2]);
            int lo = hex_val(name[2 + idx * 2]);
            if (hi < 0 || lo < 0) {
                return MYPRINTX_ERR_VALUE;
            }
            rgb[idx] = hi * 16 + lo;
        }
        matched = 1;
    } else {
        /* 命名扩展色；未知名字（含空串）不匹配 */
        count = sizeof(NAMED_RGB_COLORS) / sizeof(NAMED_RGB_COLORS[0]);
        for (i = 0; i < count; i++) {
            if (ieq(name, NAMED_RGB_COLORS[i].name)) {
                rgb[0] = NAMED_RGB_COLORS[i].rgb[0];
                rgb[1] = NAMED_RGB_COLORS[i].rgb[1];
                rgb[2] = NAMED_RGB_COLORS[i].rgb[2];
                matched = 1;
                break;
            }
        }
    }

    if (!matched) {
        return MYPRINTX_OK; /* 未知颜色名被忽略 */
    }

    /* 追加 "38;2;r;g;b" 或 "48;2;r;g;b" */
    {
        char tmp[12];
        snprintf(tmp, sizeof(tmp), "%d", channel);
        if (*pused > 0 && buf_append(params, psize, pused, ";") != 0) {
            return MYPRINTX_ERR_BUF;
        }
        if (buf_append(params, psize, pused, tmp) != 0) return MYPRINTX_ERR_BUF;
        if (buf_append(params, psize, pused, ";2") != 0) return MYPRINTX_ERR_BUF;
        for (i = 0; i < 3; i++) {
            if (buf_append(params, psize, pused, ";") != 0) return MYPRINTX_ERR_BUF;
            if (buf_append_int(params, psize, pused, rgb[i]) != 0) {
                return MYPRINTX_ERR_BUF;
            }
        }
    }
    return MYPRINTX_OK;
}

/*
 * 根据 style 字符串返回 ANSI 样式码，未知返回 -1（忽略）。
 * 与 Python 版 style_map 一致：bold=1 / italic=3 / underline=4。
 */
static int style_code(const char *style)
{
    if (style == NULL) return -1;
    if (ieq(style, "bold"))      return 1;
    if (ieq(style, "italic"))    return 3;
    if (ieq(style, "underline")) return 4;
    return -1;
}

/* 根据 mode 名返回 MODES 下标，未找到返回 -1 */
static int mode_index(const char *mode)
{
    size_t i;
    size_t count = sizeof(MODES) / sizeof(MODES[0]);
    if (mode == NULL) return -1;
    for (i = 0; i < count; i++) {
        if (ieq(mode, MODES[i].name)) {
            return (int)i;
        }
    }
    return -1;
}

/* ---------- 公开 API：颜色序列 ---------- */

static int myprintx_color_code(const char *fg, const char *bg, const char *style,
                        char *buf, size_t size)
{
    char params[MYPRINTX_COLOR_MAX * 4];
    size_t used = 0;
    size_t out = 0;
    int sc;
    int rc;

    if (buf == NULL || size == 0) {
        return MYPRINTX_ERR_BUF;
    }
    buf[0] = '\0';

    /*
     * 依次解析 style -> fg -> bg，全部写入 params。
     * 分隔符 ';' 在每段非首个参数前统一补齐。
     */
    sc = style_code(style);
    if (sc >= 0) {
        if (buf_append_int(params, sizeof(params), &used, sc) != 0) {
            return MYPRINTX_ERR_BUF;
        }
    }

    rc = parse_color(fg, 0, params, sizeof(params), &used);
    if (rc != MYPRINTX_OK) {
        return rc;
    }
    rc = parse_color(bg, 1, params, sizeof(params), &used);
    if (rc != MYPRINTX_OK) {
        return rc;
    }

    if (used == 0) {
        return MYPRINTX_OK; /* 全部未启用 -> 空序列 */
    }

    /* 组装完整 ANSI 序列：ESC[ + params + m */
    if (buf_append(buf, size, &out, ANSI_PREFIX) != 0 ||
        buf_append(buf, size, &out, params) != 0 ||
        buf_append_char(buf, size, &out, 'm') != 0) {
        buf[0] = '\0';
        return MYPRINTX_ERR_BUF;
    }
    return MYPRINTX_OK;
}

/* ---------- 公开 API：简单打印 ---------- */

static int myprintx_print(const char *text, const char *mode,
                   const char *fg, const char *bg, const char *style)
{
    myprintx_print_opts opts;
    memset(&opts, 0, sizeof(opts));
    opts.text = text;
    opts.mode = mode;
    opts.fg_color = fg;
    opts.bg_color = bg;
    opts.style = style;
    return myprintx_print_ex(&opts);
}

static int myprintx_print_fg(const char *text, const char *mode,
                      const char *fg, const char *style)
{
    return myprintx_print(text, mode, fg, NULL, style);
}

static int myprintx_print_hex_fg(const char *text, const char *mode, const char *hex)
{
    return myprintx_print(text, mode, hex, NULL, NULL);
}

/* 校验 RGB 分量范围（对齐 Python 版：越界对应 ValueError） */
static int rgb_check(int r, int g, int b)
{
    if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255) {
        return MYPRINTX_ERR_VALUE;
    }
    return MYPRINTX_OK;
}

static int myprintx_print_rgb(const char *text, const char *mode,
                       int r, int g, int b)
{
    char fg[MYPRINTX_COLOR_MAX];
    int rc = rgb_check(r, g, b);
    if (rc != MYPRINTX_OK) {
        return rc;
    }
    snprintf(fg, sizeof(fg), "#%02X%02X%02X", r, g, b);
    return myprintx_print(text, mode, fg, NULL, NULL);
}

static int myprintx_print_rgb_bg(const char *text, const char *mode,
                          int r, int g, int b)
{
    char bg[MYPRINTX_COLOR_MAX];
    int rc = rgb_check(r, g, b);
    if (rc != MYPRINTX_OK) {
        return rc;
    }
    snprintf(bg, sizeof(bg), "#%02X%02X%02X", r, g, b);
    return myprintx_print(text, mode, NULL, bg, NULL);
}

static int myprintx_print_rgb2(const char *text, const char *mode,
                        int fr, int fgc, int fb,
                        int br, int bgc, int bb)
{
    char fg[MYPRINTX_COLOR_MAX];
    char bg[MYPRINTX_COLOR_MAX];
    int rc;
    rc = rgb_check(fr, fgc, fb);
    if (rc != MYPRINTX_OK) {
        return rc;
    }
    rc = rgb_check(br, bgc, bb);
    if (rc != MYPRINTX_OK) {
        return rc;
    }
    snprintf(fg, sizeof(fg), "#%02X%02X%02X", fr, fgc, fb);
    snprintf(bg, sizeof(bg), "#%02X%02X%02X", br, bgc, bb);
    return myprintx_print(text, mode, fg, bg, NULL);
}

/* ---------- 内部：JSON 解析与美化 ---------- */

/*
 * 极简 JSON 验证与美化器，仅用于 print 的 format 功能，
 * 支持：object / array / string / number / true / false / null，
 * 满足「字符串是否为合法 JSON」与「2 空格缩进美化」的输出需求。
 *
 * 与 Python json.dumps 的已知差异：
 *   - 数字格式化不做规范化（原样输出数字文本）
 *   - 字符串转义遵循 JSON 标准转义；非 ASCII 字符不转 \uXXXX（原样输出 UTF-8）
 *   - 不接受 Python 风格的单引号、NaN、Infinity
 */

typedef struct {
    const char *src;   /* 输入文本 */
    size_t pos;        /* 当前解析位置 */
    char *out;         /* 输出缓冲区（可为 NULL 表示仅验证） */
    size_t size;       /* 输出缓冲区大小 */
    size_t used;       /* 已写入长度 */
    int indent;        /* 当前缩进层级 */
    int failed;        /* 解析失败标记 */
    int overflow;      /* 输出溢出标记（仅验证时继续解析） */
    unsigned int depth; /* 当前嵌套深度 */
} json_ctx;

#define MYPRINTX_JSON_MAX_DEPTH 128U

static void json_out(json_ctx *c, const char *s)
{
    size_t len = strlen(s);
    if (c->out == NULL) {
        return;
    }
    if (c->used >= c->size || len > c->size - c->used - 1) {
        c->overflow = 1;
        return;
    }
    memcpy(c->out + c->used, s, len);
    c->used += len;
    c->out[c->used] = '\0';
}

static void json_indent(json_ctx *c)
{
    int i;
    json_out(c, "\n");
    for (i = 0; i < c->indent * 2; i++) {
        json_out(c, " ");
    }
}

/* 跳过空白 */
static void json_skip_ws(json_ctx *c)
{
    while (c->src[c->pos] == ' ' || c->src[c->pos] == '\t' ||
           c->src[c->pos] == '\n' || c->src[c->pos] == '\r') {
        c->pos++;
    }
}

static void json_value(json_ctx *c);

/* 解析字符串字面量（含转义），写入输出 */
static void json_string(json_ctx *c)
{
    json_out(c, "\"");
    c->pos++; /* 跳过开头 '"' */
    while (!c->failed) {
        char ch = c->src[c->pos];
        char esc[3];
        if (ch == '\0') {
            c->failed = 1; /* 未闭合 */
            return;
        }
        if (ch == '"') {
            c->pos++;
            break;
        }
        if (ch == '\\') {
            char next = c->src[c->pos + 1];
            c->pos += 2;
            switch (next) {
            case '"':  json_out(c, "\\\""); break;
            case '\\': json_out(c, "\\\\"); break;
            case '/':  json_out(c, "\\/");  break;
            case 'b':  json_out(c, "\\b");  break;
            case 'f':  json_out(c, "\\f");  break;
            case 'n':  json_out(c, "\\n");  break;
            case 'r':  json_out(c, "\\r");  break;
            case 't':  json_out(c, "\\t");  break;
            case 'u': {
                /* \uXXXX：先确认剩余长度，再验证 4 位十六进制。 */
                int i;
                if (strlen(c->src + c->pos) < 4) {
                    c->failed = 1;
                    return;
                }
                for (i = 0; i < 4; i++) {
                    if (hex_val(c->src[c->pos + (size_t)i]) < 0) {
                        c->failed = 1;
                        return;
                    }
                }
                esc[0] = '\\';
                esc[1] = 'u';
                esc[2] = '\0';
                json_out(c, esc);
                {
                    char quad[5];
                    memcpy(quad, c->src + c->pos, 4);
                    quad[4] = '\0';
                    json_out(c, quad);
                }
                c->pos += 4;
                break;
            }
            default:
                c->failed = 1;
                return;
            }
            continue;
        }
        if ((unsigned char)ch < 0x20) {
            c->failed = 1; /* 字符串内不允许裸控制字符 */
            return;
        }
        esc[0] = ch;
        esc[1] = '\0';
        json_out(c, esc);
        c->pos++;
    }
    json_out(c, "\"");
}

/* 解析数字字面量（JSON 语法校验） */
static void json_number(json_ctx *c)
{
    size_t start = c->pos;
    if (c->src[c->pos] == '-') c->pos++;
    if (c->src[c->pos] == '0') {
        c->pos++;
    } else if (c->src[c->pos] >= '1' && c->src[c->pos] <= '9') {
        while (c->src[c->pos] >= '0' && c->src[c->pos] <= '9') c->pos++;
    } else {
        c->failed = 1;
        return;
    }
    if (c->src[c->pos] == '.') {
        c->pos++;
        if (c->src[c->pos] < '0' || c->src[c->pos] > '9') {
            c->failed = 1;
            return;
        }
        while (c->src[c->pos] >= '0' && c->src[c->pos] <= '9') c->pos++;
    }
    if (c->src[c->pos] == 'e' || c->src[c->pos] == 'E') {
        c->pos++;
        if (c->src[c->pos] == '+' || c->src[c->pos] == '-') c->pos++;
        if (c->src[c->pos] < '0' || c->src[c->pos] > '9') {
            c->failed = 1;
            return;
        }
        while (c->src[c->pos] >= '0' && c->src[c->pos] <= '9') c->pos++;
    }
    /* 原样输出数字文本 [start, pos) */
    {
        size_t len = c->pos - start;
        char chunk[64];
        if (len < sizeof(chunk)) {
            memcpy(chunk, c->src + start, len);
            chunk[len] = '\0';
            json_out(c, chunk);
        } else {
            /* 超长数字：逐字符写出 */
            size_t i2;
            for (i2 = start; i2 < c->pos; i2++) {
                char one[2];
                one[0] = c->src[i2];
                one[1] = '\0';
                json_out(c, one);
            }
        }
    }
}

static void json_container(json_ctx *c, char open, char close)
{
    if (c->depth >= MYPRINTX_JSON_MAX_DEPTH) {
        c->failed = 1;
        return;
    }
    c->depth++;
    json_out(c, open == '{' ? "{" : "[");
    c->indent++;
    c->pos++; /* 跳过开括号 */
    json_skip_ws(c);
    if (c->src[c->pos] == close) {
        c->pos++;
        c->indent--;
        c->depth--;
        json_out(c, close == '}' ? "}" : "]");
        return;
    }
    for (;;) {
        json_indent(c);
        if (open == '{') {
            /* key 必须是字符串 */
            if (c->src[c->pos] != '"') {
                c->failed = 1;
                return;
            }
            json_string(c);
            if (c->failed) return;
            json_skip_ws(c);
            if (c->src[c->pos] != ':') {
                c->failed = 1;
                return;
            }
            c->pos++;
            json_skip_ws(c);
            json_out(c, ": ");
        }
        json_value(c);
        if (c->failed) return;
        json_skip_ws(c);
        if (c->src[c->pos] == ',') {
            json_out(c, ",");
            c->pos++;
            json_skip_ws(c);
            continue;
        }
        if (c->src[c->pos] == close) {
            c->pos++;
            break;
        }
        c->failed = 1;
        return;
    }
    c->indent--;
    /* 闭括号带外层缩进（对齐 Python json.dumps 的 2 空格缩进） */
    {
        char pad[32];
        int pad_len = c->indent * 2;
        int pi;
        if (pad_len >= (int)sizeof(pad)) pad_len = (int)sizeof(pad) - 1;
        for (pi = 0; pi < pad_len; pi++) pad[pi] = ' ';
        pad[pad_len] = '\0';
        json_out(c, "\n");
        json_out(c, pad);
        json_out(c, close == '}' ? "}" : "]");
    }
    c->depth--;
}

static void json_value(json_ctx *c)
{
    char ch = c->src[c->pos];

    if (ch == '"') {
        json_string(c);
    } else if (ch == '{') {
        json_container(c, '{', '}');
    } else if (ch == '[') {
        json_container(c, '[', ']');
    } else if (ch == 't') {
        if (strncmp(c->src + c->pos, "true", 4) == 0) {
            json_out(c, "true");
            c->pos += 4;
        } else {
            c->failed = 1;
        }
    } else if (ch == 'f') {
        if (strncmp(c->src + c->pos, "false", 5) == 0) {
            json_out(c, "false");
            c->pos += 5;
        } else {
            c->failed = 1;
        }
    } else if (ch == 'n') {
        if (strncmp(c->src + c->pos, "null", 4) == 0) {
            json_out(c, "null");
            c->pos += 4;
        } else {
            c->failed = 1;
        }
    } else if (ch == '-' || (ch >= '0' && ch <= '9')) {
        json_number(c);
    } else {
        c->failed = 1;
    }
}

/*
 * 解析并美化 JSON 文本。out 为 NULL 时仅验证。
 * 返回 1 合法且完整写入，0 非法，-1 合法但输出缓冲区不足。
 */
static int json_beautify(const char *text, char *out, size_t size)
{
    json_ctx c;
    memset(&c, 0, sizeof(c));
    c.src = text;
    c.out = out;
    c.size = size;

    json_skip_ws(&c);
    json_value(&c);
    if (c.failed) {
        return 0;
    }
    json_skip_ws(&c);
    if (c.src[c.pos] != '\0') {
        return 0; /* 尾部有剩余内容 */
    }
    return c.overflow ? -1 : 1;
}

/* ---------- 内部：list 格式化 ---------- */

static int format_list_items(const char *const *items, char *out, size_t size)
{
    size_t used = 0;
    size_t i;
    size_t count;

    if (items == NULL) {
        return MYPRINTX_ERR_ARG;
    }
    if (out == NULL || size == 0) {
        return MYPRINTX_ERR_BUF;
    }
    out[0] = '\0';

    count = 0;
    while (items[count] != NULL) count++;

    if (count == 0) {
        if (buf_append(out, size, &used, "[]") != 0) return MYPRINTX_ERR_BUF;
        return MYPRINTX_OK;
    }
    if (buf_append(out, size, &used, "[") != 0) return MYPRINTX_ERR_BUF;
    for (i = 0; i < count; i++) {
        char line_head[32];
        snprintf(line_head, sizeof(line_head), "\n  ");
        if (buf_append(out, size, &used, line_head) != 0) return MYPRINTX_ERR_BUF;
        if (buf_append(out, size, &used, items[i]) != 0) return MYPRINTX_ERR_BUF;
        if (i < count - 1) {
            if (buf_append(out, size, &used, ",") != 0) return MYPRINTX_ERR_BUF;
        }
    }
    if (buf_append(out, size, &used, "\n]") != 0) return MYPRINTX_ERR_BUF;
    return MYPRINTX_OK;
}

/* ---------- 公开 API：格式化辅助 ---------- */

static int myprintx_format_json(const char *json, char *out, size_t size)
{
    if (json == NULL) {
        return MYPRINTX_ERR_ARG;
    }
    if (out == NULL || size == 0) {
        return MYPRINTX_ERR_BUF;
    }
    int json_rc;
    out[0] = '\0';
    json_rc = json_beautify(json, out, size);
    if (json_rc > 0) {
        return MYPRINTX_OK;
    }
    if (json_rc < 0) {
        out[0] = '\0';
        return MYPRINTX_ERR_BUF;
    }
    /* 非法 JSON：原样复制（与 print 的 format="json" 行为一致） */
    if (strlen(json) + 1 > size) {
        out[0] = '\0';
        return MYPRINTX_ERR_BUF;
    }
    strcpy(out, json);
    return MYPRINTX_OK;
}

static int myprintx_format_list(const char *const *items, char *out, size_t size)
{
    return format_list_items(items, out, size);
}

/* ---------- 内部：自动前缀 ---------- */

/* 输出形如 "[prefix] text" 的前缀区段，写入 out；无前缀时 out[0]='\0' */
static int build_prefix(char *out, size_t size,
                        const myprintx_print_opts *opts)
{
    char parts[MYPRINTX_COLOR_MAX * 8];
    size_t used = 0;
    int has_any = 0;
    int manual_prefix = 0;
    const char *override = opts->prefix;

    out[0] = '\0';

    /* prefix 覆盖优先："" 关闭本次前缀，其他值覆盖 */
    if (override != NULL) {
        if (override[0] == '\0') {
            return MYPRINTX_OK; /* 本次不显示前缀 */
        }
        manual_prefix = 1;
    } else if (!G.prefix_enabled) {
        return MYPRINTX_OK;
    }

    if (manual_prefix) {
        size_t out_used = 0;
        /* 手动 ANSI 前缀：重置码插在 ']' 之前，避免颜色延续到正文 */
        size_t len = strlen(override);
        size_t reset_len = strlen(ANSI_RESET);
        int needs_reset = strstr(override, ANSI_PREFIX) != NULL &&
                          (len < reset_len ||
                           strcmp(override + len - reset_len, ANSI_RESET) != 0);
        if (buf_append_char(out, size, &out_used, '[') != 0 ||
            buf_append(out, size, &out_used, override) != 0 ||
            (needs_reset &&
             buf_append(out, size, &out_used, ANSI_RESET) != 0) ||
            buf_append_char(out, size, &out_used, ']') != 0 ||
            buf_append_char(out, size, &out_used, ' ') != 0) {
            out[0] = '\0';
            return MYPRINTX_ERR_BUF;
        }
        return MYPRINTX_OK;
    }

    /* ---- 自动前缀 ---- */

    /* 日期时间（绿色） */
    if (G.show_date || G.show_time) {
        char dt[64];
        time_t now = time(NULL);
        struct tm *tm_now = localtime(&now);
        if (tm_now == NULL) {
            return MYPRINTX_OK;
        }
        dt[0] = '\0';
        if (G.show_date) {
            strftime(dt, sizeof(dt), "%Y-%m-%d", tm_now);
        }
        if (G.show_time) {
            size_t len = strlen(dt);
            strftime(dt + len, sizeof(dt) - len,
                     G.show_date ? " %H:%M:%S" : "%H:%M:%S", tm_now);
        }
        if (used > 0 && buf_append(parts, sizeof(parts), &used, " | ") != 0) {
            return MYPRINTX_ERR_BUF;
        }
        if (buf_append(parts, sizeof(parts), &used, ANSI_PREFIX "32m") != 0 ||
            buf_append(parts, sizeof(parts), &used, dt) != 0 ||
            buf_append(parts, sizeof(parts), &used, ANSI_RESET) != 0) {
            return MYPRINTX_ERR_BUF;
        }
        has_any = 1;
    }

    /* PID（黄色） */
    if (G.show_pid == 1) {
        char tmp[32];
        snprintf(tmp, sizeof(tmp), "%d", (int)getpid());
        if (has_any && buf_append(parts, sizeof(parts), &used, " | ") != 0) {
            return MYPRINTX_ERR_BUF;
        }
        if (buf_append(parts, sizeof(parts), &used, ANSI_PREFIX "33m") != 0 ||
            buf_append(parts, sizeof(parts), &used, "pid=") != 0 ||
            buf_append(parts, sizeof(parts), &used, tmp) != 0 ||
            buf_append(parts, sizeof(parts), &used, ANSI_RESET) != 0) {
            return MYPRINTX_ERR_BUF;
        }
        has_any = 1;
    }

    /* 自定义前缀（默认颜色） */
    if (G.has_custom_prefix) {
        if (has_any && buf_append(parts, sizeof(parts), &used, " | ") != 0) {
            return MYPRINTX_ERR_BUF;
        }
        if (buf_append(parts, sizeof(parts), &used, G.custom_prefix) != 0) {
            return MYPRINTX_ERR_BUF;
        }
        has_any = 1;
    }

    /* 调用位置（蓝色） */
    if (G.show_location && opts->loc_file != NULL && opts->loc_file[0] != '\0') {
        const char *base = strrchr(opts->loc_file, '/');
#if defined(_WIN32)
        {
            const char *bs = strrchr(opts->loc_file, '\\');
            if (bs != NULL && (base == NULL || bs > base)) base = bs;
        }
#endif
        base = (base != NULL) ? base + 1 : opts->loc_file;
        {
            char loc[MYPRINTX_COLOR_MAX * 4];
            snprintf(loc, sizeof(loc), "%s:%s():%d", base,
                     opts->loc_func ? opts->loc_func : "?", opts->loc_line);
            if (has_any && buf_append(parts, sizeof(parts), &used, " | ") != 0) {
                return MYPRINTX_ERR_BUF;
            }
            if (buf_append(parts, sizeof(parts), &used, ANSI_PREFIX "34m") != 0 ||
                buf_append(parts, sizeof(parts), &used, loc) != 0 ||
                buf_append(parts, sizeof(parts), &used, ANSI_RESET) != 0) {
                return MYPRINTX_ERR_BUF;
            }
            has_any = 1;
        }
    }

    if (!has_any) {
        return MYPRINTX_OK; /* 配置开启了但没有任何段 */
    }

    /* 拼接 "[parts] " */
    {
        size_t out_used = 0;
        if (buf_append_char(out, size, &out_used, '[') != 0 ||
            buf_append(out, size, &out_used, parts) != 0 ||
            buf_append_char(out, size, &out_used, ']') != 0 ||
            buf_append_char(out, size, &out_used, ' ') != 0) {
            out[0] = '\0';
            return MYPRINTX_ERR_BUF;
        }
    }
    return MYPRINTX_OK;
}

/* ---------- 内部：格式化分发 ---------- */

/* 决定最终的输出文本；返回错误码，MYPRINTX_OK 时 text_out 指向
 * 格式化缓冲区或原文，由调用方负责生命周期 */
static int apply_format(const myprintx_print_opts *opts,
                        char *text_buf, size_t text_size,
                        const char **text_out, const char *joined)
{
    const char *fmt = opts->format;
    const char *source = (opts->items != NULL) ? joined : opts->text;

    if (fmt == NULL || fmt[0] == '\0') {
        *text_out = source;
        return MYPRINTX_OK;
    }
    if (ieq(fmt, "json")) {
        if (opts->items != NULL) {
            /* items 按 JSON 字符串数组输出，转义全部 JSON 控制字符。 */
            size_t used = 0;
            size_t i;
            size_t count = 0;
            text_buf[0] = '\0';
            while (opts->items[count] != NULL) count++;
            if (buf_append(text_buf, text_size, &used, "[") != 0) {
                return MYPRINTX_ERR_BUF;
            }
            for (i = 0; i < count; i++) {
                const unsigned char *cur = (const unsigned char *)opts->items[i];
                if (i > 0 && buf_append(text_buf, text_size, &used, ",") != 0) {
                    return MYPRINTX_ERR_BUF;
                }
                if (buf_append(text_buf, text_size, &used, "\n  \"") != 0) {
                    return MYPRINTX_ERR_BUF;
                }
                while (*cur != '\0') {
                    const char *escaped = NULL;
                    char unicode_escape[7];
                    switch (*cur) {
                    case '"': escaped = "\\\""; break;
                    case '\\': escaped = "\\\\"; break;
                    case '\b': escaped = "\\b"; break;
                    case '\f': escaped = "\\f"; break;
                    case '\n': escaped = "\\n"; break;
                    case '\r': escaped = "\\r"; break;
                    case '\t': escaped = "\\t"; break;
                    default:
                        if (*cur < 0x20) {
                            (void)snprintf(unicode_escape, sizeof(unicode_escape),
                                           "\\u%04X", (unsigned int)*cur);
                            escaped = unicode_escape;
                        }
                        break;
                    }
                    if (escaped != NULL) {
                        if (buf_append(text_buf, text_size, &used, escaped) != 0)
                            return MYPRINTX_ERR_BUF;
                    } else if (buf_append_char(text_buf, text_size, &used, (char)*cur) != 0) {
                        return MYPRINTX_ERR_BUF;
                    }
                    cur++;
                }
                if (buf_append(text_buf, text_size, &used, "\"") != 0) {
                    return MYPRINTX_ERR_BUF;
                }
            }
            if (count > 0 && buf_append(text_buf, text_size, &used, "\n") != 0) {
                return MYPRINTX_ERR_BUF;
            }
            if (buf_append(text_buf, text_size, &used, "]") != 0) {
                return MYPRINTX_ERR_BUF;
            }
            *text_out = text_buf;
            return MYPRINTX_OK;
        }
        /* text 按合法 JSON 美化，非法保持原样（对应 Python 语义） */
        {
            int json_rc = json_beautify(opts->text, text_buf, text_size);
            if (json_rc > 0) {
                *text_out = text_buf;
            } else if (json_rc < 0) {
                return MYPRINTX_ERR_BUF;
            } else {
                *text_out = opts->text;
            }
        }
        return MYPRINTX_OK;
    }
    if (ieq(fmt, "list")) {
        if (opts->items != NULL) {
            int rc = format_list_items(opts->items, text_buf, text_size);
            if (rc != MYPRINTX_OK) {
                return rc;
            }
            *text_out = text_buf;
            return MYPRINTX_OK;
        }
        *text_out = opts->text; /* text 时保持原样 */
        return MYPRINTX_OK;
    }
    if (ieq(fmt, "auto")) {
        if (opts->items != NULL) {
            int rc = format_list_items(opts->items, text_buf, text_size);
            if (rc != MYPRINTX_OK) {
                return rc;
            }
            *text_out = text_buf;
            return MYPRINTX_OK;
        }
        {
            int json_rc = json_beautify(opts->text, text_buf, text_size);
            if (json_rc > 0) {
                *text_out = text_buf;
            } else if (json_rc < 0) {
                return MYPRINTX_ERR_BUF;
            } else {
                *text_out = opts->text;
            }
        }
        return MYPRINTX_OK;
    }
    return MYPRINTX_ERR_ARG; /* 未知 format */
}

/* ---------- 公开 API：扩展打印 ---------- */

static int myprintx_print_ex(const myprintx_print_opts *opts)
{
    char code_buf[MYPRINTX_COLOR_MAX * 4];
    char prefix_buf[MYPRINTX_COLOR_MAX * 8];
    char text_buf[MYPRINTX_OUTPUT_MAX];
    char joined_buf[MYPRINTX_OUTPUT_MAX];
    const char *text_out;
    const char *tag = NULL;
    const char *effective_fg;
    const char *effective_style;
    const char *sep;
    const char *end;
    FILE *file;
    int mi;
    int rc;
    size_t i;

    if (opts == NULL) {
        return MYPRINTX_ERR_ARG;
    }
    if (opts->text == NULL && opts->items == NULL) {
        return MYPRINTX_ERR_ARG; /* 无正文（对应 Python 无参数时的 text 检查） */
    }
    if (!G.show) {
        return MYPRINTX_OK; /* 总开关屏蔽 */
    }

    mi = mode_index(opts->mode);
    if (opts->mode != NULL && mi < 0) {
        return MYPRINTX_ERR_ARG;
    }

    /* 分类开关：只拦截对应 mode */
    if (mi == 0 && !G.show_info)  return MYPRINTX_OK;
    if (mi == 1 && !G.show_warn)  return MYPRINTX_OK;
    if (mi == 2 && !G.show_error) return MYPRINTX_OK;
    if (mi == 3 && !G.show_debug) return MYPRINTX_OK;

    tag = (mi >= 0) ? MODE_TAGS[mi] : NULL;
    effective_fg = opts->fg_color;
    effective_style = opts->style;
    if (mi >= 0) {
        if (effective_fg == NULL)     effective_fg = MODES[mi].fg;
        if (effective_style == NULL)  effective_style = MODES[mi].style;
    }

    /* format 校验放最前面：未知 format 立即报错 */
    if (opts->format != NULL && opts->format[0] != '\0' &&
        !ieq(opts->format, "json") && !ieq(opts->format, "list") &&
        !ieq(opts->format, "auto")) {
        return MYPRINTX_ERR_ARG;
    }

    /* 拼接 items（对应 Python sep 连接） */
    sep = (opts->sep != NULL) ? opts->sep : " ";
    if (opts->items != NULL) {
        size_t used = 0;
        size_t count = 0;
        joined_buf[0] = '\0';
        while (opts->items[count] != NULL) count++;
        for (i = 0; i < count; i++) {
            if (i > 0 && buf_append(joined_buf, sizeof(joined_buf), &used, sep) != 0) {
                return MYPRINTX_ERR_BUF;
            }
            if (opts->items[i] == NULL) {
                return MYPRINTX_ERR_ARG;
            }
            if (buf_append(joined_buf, sizeof(joined_buf), &used, opts->items[i]) != 0) {
                return MYPRINTX_ERR_BUF;
            }
        }
    }

    /* 格式化 */
    rc = apply_format(opts, text_buf, sizeof(text_buf), &text_out,
                      (opts->items != NULL) ? joined_buf : NULL);
    if (rc != MYPRINTX_OK) {
        return rc;
    }

    /* 颜色序列 */
    rc = myprintx_color_code(effective_fg, opts->bg_color, effective_style,
                             code_buf, sizeof(code_buf));
    if (rc != MYPRINTX_OK) {
        return rc;
    }

    /* 前缀 */
    rc = build_prefix(prefix_buf, sizeof(prefix_buf), opts);
    if (rc != MYPRINTX_OK) {
        return rc;
    }

    /* 组装输出：prefix + [tag ] + color + text + reset + end */
    end = (opts->end != NULL) ? opts->end : "\n";
    file = (opts->file != NULL) ? opts->file : stdout;

    if ((prefix_buf[0] != '\0' && fputs(prefix_buf, file) == EOF) ||
        (tag != NULL && (fputs(tag, file) == EOF || fputc(' ', file) == EOF)) ||
        (code_buf[0] != '\0' && fputs(code_buf, file) == EOF) ||
        fputs(text_out, file) == EOF ||
        (code_buf[0] != '\0' && fputs(ANSI_RESET, file) == EOF) ||
        fputs(end, file) == EOF) {
        return MYPRINTX_ERR_IO;
    }
    if (opts->flush && fflush(file) != 0) {
        return MYPRINTX_ERR_IO;
    }
    return MYPRINTX_OK;
}

/* ---------- 公开 API：快捷输出 ---------- */

static int myprintx_info(const char *text)
{
    return myprintx_print(text, "info", NULL, NULL, NULL);
}

static int myprintx_warn(const char *text)
{
    return myprintx_print(text, "warn", NULL, NULL, NULL);
}

static int myprintx_error(const char *text)
{
    return myprintx_print(text, "error", NULL, NULL, NULL);
}

static int myprintx_debug(const char *text)
{
    return myprintx_print(text, "debug", NULL, NULL, NULL);
}

static int myprintx_exception(const char *text)
{
    char full[MYPRINTX_COLOR_MAX * 8];
    char err_desc[256];
    int saved_errno = errno;
    const char *err_text = strerror(saved_errno);
    snprintf(err_desc, sizeof(err_desc), "errno=%d (%s)", saved_errno,
             err_text != NULL ? err_text : "unknown error");
    if (text != NULL && text[0] != '\0') {
        snprintf(full, sizeof(full), "%s\n%s", text, err_desc);
    } else {
        snprintf(full, sizeof(full), "%s", err_desc);
    }
    return myprintx_print(full, "error", NULL, NULL, NULL);
}

/* ---------- 公开 API：自动前缀 ---------- */

static int myprintx_patch_prefix(int show_date, int show_time,
                          const char *custom_prefix,
                          int show_location, int show_pid)
{
    if (custom_prefix != NULL) {
        if (strlen(custom_prefix) >= sizeof(G.custom_prefix)) {
            return MYPRINTX_ERR_TYPE;
        }
        snprintf(G.custom_prefix, sizeof(G.custom_prefix), "%s", custom_prefix);
    }
    G.has_custom_prefix = (custom_prefix != NULL && custom_prefix[0] != '\0');
    G.show_date = show_date;
    G.show_time = show_time;
    G.show_location = show_location;
    G.show_pid = show_pid; /* -1 自动（当前等同 0），0 关，1 开 */
    G.prefix_enabled = 1;
    return MYPRINTX_OK;
}

static void myprintx_unpatch_prefix(void)
{
    G.prefix_enabled = 0;
    G.show_date = 0;
    G.show_time = 0;
    G.has_custom_prefix = 0;
    G.show_location = 0;
    G.show_pid = 0;
}

/* ---------- 公开 API：显示开关 ---------- */

static void myprintx_set_show(int enable)
{
    G.show = enable ? 1 : 0;
}

static int myprintx_is_show(void)
{
    return G.show;
}

static void myprintx_show_debug(int enable) { G.show_debug = enable ? 1 : 0; }
static void myprintx_show_info(int enable)  { G.show_info  = enable ? 1 : 0; }
static void myprintx_show_warn(int enable)  { G.show_warn  = enable ? 1 : 0; }
static void myprintx_show_error(int enable) { G.show_error = enable ? 1 : 0; }

/* ---------- 内部：单调时钟 ---------- */

static double now_monotonic(void)
{
#if defined(_WIN32)
    LARGE_INTEGER freq;
    LARGE_INTEGER counter;
    if (QueryPerformanceFrequency(&freq) && freq.QuadPart > 0 &&
        QueryPerformanceCounter(&counter)) {
        return (double)counter.QuadPart / (double)freq.QuadPart;
    }
    return (double)GetTickCount() / 1000.0;
#else
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
    }
    {
        struct timeval tv;
        if (gettimeofday(&tv, NULL) == 0) {
            return (double)tv.tv_sec + (double)tv.tv_usec / 1e6;
        }
    }
    /* 极端平台降级：明确返回 wall-clock epoch，而非语义不同的 CPU 时间。 */
    return (double)time(NULL);
#endif
}

/* ---------- 公开 API：计时器 ---------- */

static int myprintx_timer_start(const char *name)
{
    timer_node *node;

    if (name == NULL || name[0] == '\0') {
        return MYPRINTX_ERR_ARG;
    }
    if (strlen(name) >= MYPRINTX_NAME_MAX) {
        return MYPRINTX_ERR_TYPE;
    }

    /* 检查重名 */
    for (node = G.timers; node != NULL; node = node->next) {
        if (ieq(node->name, name)) {
            return MYPRINTX_ERR_STATE;
        }
    }

    node = (timer_node *)malloc(sizeof(timer_node));
    if (node == NULL) {
        return MYPRINTX_ERR_MEMORY;
    }
    snprintf(node->name, sizeof(node->name), "%s", name);
    node->start = now_monotonic();
    node->next = G.timers;
    G.timers = node;
    return MYPRINTX_OK;
}

static int myprintx_timer_end(const char *name, double *elapsed_out)
{
    timer_node **pp;
    timer_node *node;
    double elapsed;

    if (name == NULL) {
        return MYPRINTX_ERR_ARG;
    }

    for (pp = &G.timers; *pp != NULL; pp = &(*pp)->next) {
        if (ieq((*pp)->name, name)) {
            break;
        }
    }
    if (*pp == NULL) {
        return MYPRINTX_ERR_STATE;
    }
    node = *pp;
    *pp = node->next;

    elapsed = now_monotonic() - node->start;
    free(node);

    if (elapsed_out != NULL) {
        *elapsed_out = elapsed;
    }
    /* 输出计时结果（受总开关 / 前缀控制） */
    return timer_report(name, elapsed);
}

static double myprintx_timer_elapsed(const char *name)
{
    timer_node *node;
    if (name == NULL) return -1.0;
    for (node = G.timers; node != NULL; node = node->next) {
        if (ieq(node->name, name)) {
            return now_monotonic() - node->start;
        }
    }
    return -1.0;
}

static void myprintx_timer_clear(void)
{
    timer_node *node = G.timers;
    while (node != NULL) {
        timer_node *next = node->next;
        free(node);
        node = next;
    }
    G.timers = NULL;
}

/* ---------- 内部：计时结果输出（供各计时出口共用） ---------- */

static int timer_report(const char *name, double elapsed)
{
    char line[MYPRINTX_COLOR_MAX * 4];
    size_t used = 0;
    char num[32];

    if (!G.show) {
        return MYPRINTX_OK;
    }
    snprintf(num, sizeof(num), "%.3f", elapsed);
    line[0] = '\0';
    if (buf_append(line, sizeof(line), &used, "[TIMER] ") != 0 ||
        buf_append(line, sizeof(line), &used, name) != 0 ||
        buf_append(line, sizeof(line), &used, " | 耗时 ") != 0 ||
        buf_append(line, sizeof(line), &used, num) != 0 ||
        buf_append(line, sizeof(line), &used, " 秒") != 0) {
        return MYPRINTX_ERR_BUF;
    }
    {
        /* 走通用打印以获得前缀与颜色能力 */
        myprintx_print_opts opts;
        memset(&opts, 0, sizeof(opts));
        opts.text = line;
        return myprintx_print_ex(&opts);
    }
}

/* ---------- 作用域计时 / 函数计时 ---------- */

static int myprintx_timer_scope_begin(myprintx_timer_scope *scope,
                                      const char *name)
{
    if (scope == NULL) {
        return MYPRINTX_ERR_ARG;
    }
    memset(scope, 0, sizeof(*scope));
    scope->elapsed = -1.0;
    if (name == NULL || name[0] == '\0') {
        return MYPRINTX_ERR_ARG;
    }
    if (strlen(name) >= sizeof(scope->name)) {
        return MYPRINTX_ERR_TYPE;
    }
    strcpy(scope->name, name);
    scope->start = now_monotonic();
    scope->active = 1;
    return MYPRINTX_OK;
}

static int myprintx_timer_scope_end(myprintx_timer_scope *scope)
{
    if (scope == NULL) {
        return MYPRINTX_ERR_ARG;
    }
    if (!scope->active) {
        return MYPRINTX_ERR_STATE; /* 重复 end 或未 begin */
    }
    scope->elapsed = now_monotonic() - scope->start;
    scope->active = 0;
    return timer_report(scope->name, scope->elapsed);
}

static int myprintx_timer_run(const char *name, void (*function)(void),
                              double *elapsed_out)
{
    double start;
    double elapsed;
    int rc;

    if (name == NULL || name[0] == '\0' || function == NULL) {
        return MYPRINTX_ERR_ARG;
    }
    if (strlen(name) >= MYPRINTX_NAME_MAX) {
        return MYPRINTX_ERR_TYPE;
    }
    start = now_monotonic();
    function();
    elapsed = now_monotonic() - start;
    if (elapsed_out != NULL) {
        *elapsed_out = elapsed;
    }
    rc = timer_report(name, elapsed);
    return rc;
}

/* ---------- 公开 API：命名空间接口 ---------- */

const myprintx_namespace myprintx = {
    /* 1. 简单打印 */
    myprintx_print,
    myprintx_print_ex,

    /* 2. 颜色快捷方式 */
    myprintx_print_fg,
    myprintx_print_hex_fg,
    myprintx_print_rgb,
    myprintx_print_rgb_bg,
    myprintx_print_rgb2,

    /* 3. 快捷输出 */
    myprintx_info,
    myprintx_warn,
    myprintx_error,
    myprintx_exception,
    myprintx_debug,

    /* 4. 自动前缀 */
    myprintx_patch_prefix,
    myprintx_unpatch_prefix,

    /* 5. 显示开关 */
    myprintx_set_show,
    myprintx_is_show,
    myprintx_show_debug,
    myprintx_show_info,
    myprintx_show_warn,
    myprintx_show_error,

    /* 6. 运行计时 */
    myprintx_timer_start,
    myprintx_timer_end,
    myprintx_timer_elapsed,
    myprintx_timer_clear,
    myprintx_timer_scope_begin,
    myprintx_timer_scope_end,

    /* 6b. 函数计时 */
    myprintx_timer_run,

    /* 7. 格式化辅助 */
    myprintx_format_json,
    myprintx_format_list,

    /* 8. 颜色序列生成 */
    myprintx_color_code,
};
