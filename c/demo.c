/*
 * myprintx C 版本 —— 演示程序（视觉验证）
 *
 * 编译运行（直接编译源文件）：
 *   gcc -Ic demo.c c/myprintx.c -o demo && ./demo
 *
 * 或链接共享库（见 c/README.md 编译 libmyprintx.so）：
 *   gcc -Ic demo.c -Lc -lmyprintx -o demo && LD_LIBRARY_PATH=c ./demo
 */

#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "myprintx.h"

/* 供 timer_run 演示用的无参函数 */
static void workload(void)
{
    volatile long sum = 0;
    long i;
    for (i = 0; i < 200000; i++) sum += i;
}

int main(void)
{
    /* ---- 颜色 / 样式 ---- */
    myprintx.print("普通输出", NULL, NULL, NULL, NULL);
    myprintx.print("成功", NULL, "green", NULL, "bold");
    myprintx.print("警告", NULL, "yellow", NULL, "underline");
    myprintx.print("提示", NULL, NULL, NULL, "italic");
    myprintx.print("错误", NULL, "white", "red", NULL);
    myprintx.print("蓝底白字", NULL, "white", "blue", NULL);

    /* ---- 扩展颜色 ---- */
    myprintx.print("橙色", NULL, "orange", NULL, NULL);
    myprintx.print("十六进制颜色", NULL, "#FF8800", NULL, NULL);
    myprintx.print_rgb("RGB 颜色", NULL, 255, 136, 0);
    myprintx.print_rgb_bg("自定义背景", NULL, 16, 32, 48);
    myprintx.print_rgb2("前景+背景", NULL, 255, 255, 255, 16, 32, 48);
    myprintx.print("bg_ 前缀背景", NULL, "white", "bg_red", NULL);

    /* ---- mode 快捷语义 ---- */
    myprintx.print("系统初始化完成", "info", NULL, NULL, NULL);
    myprintx.print("配置文件缺少部分字段", "warn", NULL, NULL, NULL);
    myprintx.print("数据库连接失败", "error", NULL, NULL, NULL);
    myprintx.print("缓存刷新完成", "debug", NULL, NULL, NULL);
    myprintx.print("自定义警告", "warn", "orange", NULL, "underline");

    /* ---- 多参数 / sep / end ---- */
    {
        const char *items[] = { "a", "b", "c", NULL };
        myprintx_print_opts opts;
        memset(&opts, 0, sizeof(opts));
        opts.items = items;
        myprintx.print_ex(&opts);           /* a b c */
        opts.sep = "-";
        myprintx.print_ex(&opts);           /* a-b-c */
        opts.sep = NULL;
        opts.end = "";
        opts.fg_color = "cyan";
        myprintx.print_ex(&opts);           /* a b c（不换行） */
        myprintx.print("<- 不换行拼接", NULL, NULL, NULL, NULL);
    }

    /* ---- 格式化输出 ---- */
    {
        myprintx_print_opts opts;
        memset(&opts, 0, sizeof(opts));
        opts.text = "{\"name\":\"demo\",\"items\":[1,2]}";
        opts.format = "json";
        myprintx.print_ex(&opts);

        opts.format = "auto";
        myprintx.print_ex(&opts);           /* dict 字符串自动按 JSON 美化 */

        opts.text = "普通文本";
        myprintx.print_ex(&opts);           /* 非法 JSON 原样输出 */

        {
            const char *items[] = { "apple", "banana", "cherry", NULL };
            memset(&opts, 0, sizeof(opts));
            opts.items = items;
            opts.format = "list";
            myprintx.print_ex(&opts);
        }
    }

    /* ---- 显示开关 ---- */
    myprintx.print("调试输出", NULL, NULL, NULL, NULL);
    myprintx.set_show(0);
    myprintx.print("这行不会输出", NULL, NULL, NULL, NULL);
    printf("is_show()=%d\n", myprintx.is_show());
    myprintx.set_show(1);
    myprintx.print("恢复输出", NULL, NULL, NULL, NULL);

    myprintx.debug("快捷调试输出");
    myprintx.show_debug(0);                 /* 只屏蔽 debug */
    myprintx.debug("这行不会输出");
    myprintx.info("这行仍然输出");
    myprintx.show_debug(1);                 /* 恢复 debug */
    myprintx.debug("调试输出恢复了");

    /* ---- 自动前缀 ---- */
    myprintx.patch_prefix(1, 1, "应用", 1, 0);
    {
        /* MYPRINTX_PRINT_EX 宏自动填充调用位置 */
        MYPRINTX_PRINT_EX(.text = "启动成功", .fg_color = "green");
        MYPRINTX_PRINT_EX(.text = "任务执行中", .fg_color = "cyan");
        MYPRINTX_PRINT_EX(.text = "临时标签", .prefix = "任务",
                          .fg_color = "#FF8800");
        MYPRINTX_PRINT_EX(.text = "本次不显示前缀", .prefix = "");
        MYPRINTX_PRINT_EX(.text = "继续使用自动前缀");
    }
    myprintx.unpatch_prefix();

    /* ---- 快捷输出 / exception ---- */
    myprintx.info("系统初始化完成");
    myprintx.warn("配置文件缺少部分字段");
    myprintx.error("数据库连接失败");
    myprintx.debug("缓存刷新完成");
    errno = 2;
    myprintx.exception("计算失败");

    /* ---- 计时 ---- */
    myprintx.timer_start("下载");
    {
        volatile long sum = 0;
        long i;
        for (i = 0; i < 1000000; i++) sum += i;
    }
    {
        double elapsed = 0.0;
        myprintx.timer_end("下载", &elapsed);
        printf("elapsed = %.6f 秒\n", elapsed);
    }

    /* ---- 作用域计时（对应 Python with myprintx.timer(...)） ---- */
    MYPRINTX_TIMER_SCOPE(scope, "数据处理") {
        volatile long sum = 0;
        long i;
        for (i = 0; i < 500000; i++) sum += i;
    }
    printf("scope.elapsed = %.6f 秒\n", scope.elapsed);

    /* 手动成对调用：提前 return / goto 的路径自己保证 end */
    {
        myprintx_timer_scope manual;
        if (myprintx.timer_scope_begin(&manual, "手动作用域") == MYPRINTX_OK) {
            volatile long sum = 0;
            long i;
            for (i = 0; i < 100000; i++) sum += i;
            myprintx.timer_scope_end(&manual);
        }
    }

    /* ---- 函数计时（对应 Python @myprintx.timer(...)） ---- */
    {
        double elapsed = 0.0;
        myprintx.timer_run("计算", workload, &elapsed);
        printf("run elapsed = %.6f 秒\n", elapsed);
    }

    /* ---- 错误返回码 ---- */
    if (myprintx.print_rgb("越界RGB", NULL, 300, 0, 0) == MYPRINTX_ERR_VALUE) {
        myprintx.print("(RGB 越界已被拦截，返回 MYPRINTX_ERR_VALUE)", "debug",
                    NULL, NULL, NULL);
    }
    if (myprintx.print("x", "unknown_mode", NULL, NULL, NULL) == MYPRINTX_ERR_ARG) {
        myprintx.print("(未知 mode 已被拦截，返回 MYPRINTX_ERR_ARG)", "debug",
                    NULL, NULL, NULL);
    }
    if (myprintx.timer_end("未启动的计时器", NULL) == MYPRINTX_ERR_STATE) {
        myprintx.print("(结束未启动的计时器返回 MYPRINTX_ERR_STATE)", "debug",
                    NULL, NULL, NULL);
    }

    /* ---- 命名空间风格：myprintx.print / myprintx.warn / ... ---- */
    myprintx.print("普通输出（命名空间）", NULL, NULL, NULL, NULL);
    myprintx.print("成功（命名空间）", NULL, "green", NULL, "bold");
    myprintx.info("系统初始化完成（命名空间）");
    myprintx.warn("配置文件缺少部分字段（命名空间）");
    myprintx.error("数据库连接失败（命名空间）");
    myprintx.debug("缓存刷新完成（命名空间）");
    myprintx.print_rgb("RGB（命名空间）", NULL, 255, 136, 0);
    myprintx.patch_prefix(0, 0, "NS", 0, 0);
    myprintx.info("带自动前缀（命名空间）");
    myprintx.unpatch_prefix();
    myprintx.set_show(0);
    myprintx.info("这行不输出（命名空间）");
    myprintx.set_show(1);
    myprintx.timer_start("ns计时");
    myprintx.timer_end("ns计时", NULL);
    myprintx.timer_clear();

    /* ---- 颜色序列嵌入自定义格式 ---- */
    {
        char code[MYPRINTX_COLOR_MAX * 4];
        if (myprintx.color_code("#FF8800", "#101F30", "bold",
                                code, sizeof(code)) == MYPRINTX_OK) {
            printf("嵌入用法: %s自定义内容\033[0m (序列: %s)\n", code, code);
        }
    }

    myprintx.timer_clear();
    return 0;
}
