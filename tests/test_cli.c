/**
 * @file tests/test_cli.c
 * @brief 命令行端到端回归测试：用脚本化输入跑真实的 main.exe，核对输出文案。
 *
 * 覆盖组装、打印（紧凑/美化）、按值/按键查询、解析成功与失败、重复键、
 * 超长输入与退出流程，确保 CLI 的菜单流程与提示文案保持兼容。
 *
 * 用法：tests/test_cli.exe [main.exe 路径]（默认使用当前目录下的 main.exe）
 */

#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
/* glibc 在 -std=c11 严格模式下默认隐藏 popen/pclose，需显式开启 POSIX 接口 */
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define POPEN  _popen
#define PCLOSE _pclose
#else
#define POPEN  popen
#define PCLOSE pclose
#endif

static int g_checks = 0;
static int g_failed = 0;

static void check_contains(const char* case_name, const char* output,
                           const char* needle, const char* what) {
    g_checks++;
    if (!output || !strstr(output, needle)) {
        g_failed++;
        printf("  [失败] %s / %s\n         期望包含：%s\n", case_name, what, needle);
    }
}

static void check_true(const char* case_name, const char* what, bool ok) {
    g_checks++;
    if (!ok) {
        g_failed++;
        printf("  [失败] %s / %s\n", case_name, what);
    }
}

/* 运行一次命令行用例：把脚本写入临时文件，用重定向喂给被测程序并收集输出 */
static char* run_script(const char* exe, size_t index, const char* script) {
    char path[64];
    snprintf(path, sizeof(path), "cli_script_%llu.txt", (unsigned long long)index);

    FILE* file = fopen(path, "wb");
    if (!file) {
        printf("  [失败] 无法创建临时脚本 %s\n", path);
        g_failed++;
        return NULL;
    }
    fputs(script, file);
    fclose(file);

    char cmd[512];
#if defined(_WIN32)
    /*
     * cmd.exe 在命令以引号开头时会吞掉首尾引号，因此这里用最外层的
     * 一对引号包住整条命令（这是 cmd /c 的经典写法）。
     */
    snprintf(cmd, sizeof(cmd), "\"\"%s\" < \"%s\"\"", exe, path);
#else
    snprintf(cmd, sizeof(cmd), "\"%s\" < \"%s\"", exe, path);
#endif

    FILE* pipe = POPEN(cmd, "r");
    if (!pipe) {
        printf("  [失败] 无法启动被测程序：%s\n", cmd);
        g_failed++;
        remove(path);
        return NULL;
    }

    size_t cap = 65536;
    size_t len = 0;
    char* out = (char*)malloc(cap);
    if (!out) {
        PCLOSE(pipe);
        remove(path);
        return NULL;
    }
    out[0] = '\0';

    char chunk[4096];
    while (fgets(chunk, sizeof(chunk), pipe)) {
        size_t n = strlen(chunk);
        if (len + n + 1 > cap) {
            while (len + n + 1 > cap) cap *= 2;
            char* grown = (char*)realloc(out, cap);
            if (!grown) {
                free(out);
                PCLOSE(pipe);
                remove(path);
                return NULL;
            }
            out = grown;
        }
        memcpy(out + len, chunk, n);
        len += n;
        out[len] = '\0';
    }

    PCLOSE(pipe);
    remove(path);
    return out;
}

typedef struct {
    const char* name;       /* 用例名 */
    const char* script;     /* 喂给程序的输入脚本 */
    const char* expect[10]; /* 期望包含的输出片段（NULL 结束） */
} CliCase;

static const CliCase g_cases[] = {
    {
        "组装-打印紧凑-查键-查值-退出",
        "1\ny\nname\n1\nAlice\ny\nage\n2\n20\nn\n1\n0\n2\n0\nname\n2\n1\nAlice\n0\n0\n",
        { "========== JSON 组装 ==========",
          " JSON组装完成：",
          "{\"name\": \"Alice\", \"age\": 20 }",
          "找到键 name ，值为 \"Alice\"",
          "找到值 Alice ，键为 name",
          NULL }
    },
    {
        "组装-打印美化",
        "1\ny\nscore\n3\n92.5\nn\n1\n1\n0\n0\n",
        { "{\n    \"score\": 92.5\n}", NULL }
    },
    {
        "组装-布尔与null",
        "1\ny\nflag\n4\ntrue\ny\nextra\n5\nn\n1\n0\n0\n0\n",
        { "{\"flag\": true, \"extra\": null }", NULL }
    },
    {
        "组装-数组与嵌套对象-美化打印",
        "1\ny\nname\n1\nAlice\ny\nage\n2\n20\ny\ntags\n6\n"
        "y\n1\nc\ny\n5\ny\n2\n20\nn\n"
        "y\ninfo\n7\ny\nschool\n1\nSWPU\nn\nn\n"
        "1\n1\n0\n0\n",
        { " JSON组装完成：",
          "null",
          "[",
          "]",
          "{",
          "}",
          "{\n    \"name\": \"Alice\",\n    \"age\": 20,\n    \"tags\": [\n        \"c\",\n"
          "        null,\n        20\n    ],\n    \"info\": {\n        \"school\": \"SWPU\"\n    }\n}",
          NULL }
    },
    {
        "组装-嵌套数组（数组套数组）",
        "1\ny\nmatrix\n6\ny\n6\ny\n2\n1\nn\n"
        "y\n6\ny\n2\n2\nn\nn\nn\n1\n0\n0\n0\n",
        { "{\"matrix\": [[1 ], [2 ] ] }", NULL }
    },
    {
        "组装-重复键提示",
        "1\ny\ndup\n2\n1\ny\ndup\n2\n2\nn\n1\n0\n0\n0\n",
        { "键 \"dup\" 已存在，本次输入已忽略",
          "{\"dup\": 1 }",
          NULL }
    },
    {
        "组装-未添加任何键值对",
        "1\nn\n0\n",
        { "未添加任何键值对", "程序已退出。", NULL }
    },
    {
        "解析-数组/嵌套对象/null-美化打印",
        "2\ny\n{\"a\":1,\"b\":[1,2,null],\"c\":{\"d\":true}}\n1\n1\n0\n0\n",
        { "输入json格式正确，解析成功",
          "{\n    \"a\": 1,\n    \"b\": [\n        1,\n        2,\n        null\n    ],\n    \"c\": {\n        \"d\": true\n    }\n}",
          "退出 JSON 解析功能",
          "程序已退出。",
          NULL }
    },
    {
        "解析-非法JSON提示",
        "2\ny\n{a:1}\nn\n0\n",
        { "输入的 JSON 字符串格式错误，请重新输入", "退出 JSON 解析功能", NULL }
    },
    {
        "解析-空输入提示",
        "2\ny\n\nn\n0\n",
        { "输入为空，请重新输入", NULL }
    },
    {
        "解析-非对象根节点提示",
        "2\ny\n[1,2,3]\nn\n0\n",
        { "输入的 JSON 字符串不是以 '{' 开头或者不是以 '}' 结尾，请重新输入", NULL }
    },
    {
        "解析-重复键提示并保留先出现的值",
        "2\ny\n{\"a\":1,\"a\":2}\n1\n0\n0\n0\n",
        { "输入的 JSON 字符串存在重复键，已保留先出现的值",
          "输入json格式正确，解析成功",
          "{\"a\": 1 }",
          NULL }
    },
    {
        "解析-转义字符往返一致",
        "2\ny\n{\"s\":\"a\\\"b\\\\c\\n\"}\n1\n0\n0\n0\n",
        { "{\"s\": \"a\\\"b\\\\c\\n\" }", NULL }
    },
    {
        "解析-查询未找到",
        "2\ny\n{\"k\":\"v\"}\n2\n0\nzzz\n2\n1\nzzz\n0\n0\n",
        { "未找到键 zzz", "未找到值 zzz", NULL }
    },
    {
        "菜单-无效输入提示",
        "x\n9\n0\n",
        { "输入无效，请重新输入。", "无效选项，请重新输入。", "程序已退出。", NULL }
    },
    {
        "解析-组装流程可连续使用",
        "1\ny\nk\n1\nv\nn\n0\n2\ny\n{\"k\":1}\n0\n0\n",
        { "退出 JSON 组装功能", "输入json格式正确，解析成功", "退出 JSON 解析功能", NULL }
    },
};

/* 超长输入的端到端用例：脚本与期望值都需要动态构造 */
static void run_long_input_case(const char* exe) {
    const char* name = "解析-超长输入（动态缓冲，旧版本会截断）";
    const size_t n = 5000;

    char* json = (char*)malloc(n + 32);
    char* script = (char*)malloc(n + 64);
    char* expected = (char*)malloc(n + 32);
    if (!json || !script || !expected) {
        printf("  [失败] %s / 分配内存失败\n", name);
        g_failed++;
        free(json); free(script); free(expected);
        return;
    }

    /* {"long":"aaaa...."} 作为一行 JSON 文本 */
    size_t pos = 0;
    memcpy(json + pos, "{\"long\":\"", 9); pos += 9;
    memset(json + pos, 'a', n); pos += n;
    json[pos++] = '"';
    json[pos++] = '}';
    json[pos] = '\0';

    snprintf(script, n + 64, "2\ny\n%s\n1\n0\n0\n0\n", json);

    /* 期望输出里能看到完整的 5000 个 a，说明没有被截断 */
    size_t e = 0;
    memcpy(expected + e, "{\"long\": \"", 10); e += 10;
    memset(expected + e, 'a', n); e += n;
    memcpy(expected + e, "\" }", 4); e += 4;

    char* output = run_script(exe, 100, script);
    check_contains(name, output, "输入json格式正确，解析成功", "解析成功提示");
    check_contains(name, output, expected, "输出完整未截断");

    free(output);
    free(json);
    free(script);
    free(expected);
}

int main(int argc, char** argv) {
    const char* exe = argc > 1 ? argv[1] : "main.exe";

    printf("========== 命令行端到端回归测试 ==========\n");
    printf("被测程序：%s\n", exe);

    for (size_t i = 0; i < sizeof(g_cases) / sizeof(g_cases[0]); i++) {
        const CliCase* item = &g_cases[i];
        printf("\n[ 用例 ] %s\n", item->name);

        char* output = run_script(exe, i, item->script);
        check_true(item->name, "被测程序返回了输出", output != NULL);
        if (!output) continue;

        for (int k = 0; k < 10 && item->expect[k]; k++) {
            check_contains(item->name, output, item->expect[k], "输出片段");
        }
        free(output);
    }

    printf("\n[ 用例 ] 超长输入\n");
    run_long_input_case(exe);

    printf("\n========== 测试汇总 ==========\n");
    printf("断言总数：%d\n", g_checks);
    printf("失败数量：%d\n", g_failed);

    if (g_failed == 0) {
        printf("结果：全部通过\n");
        return 0;
    }

    printf("结果：存在失败用例\n");
    return 1;
}
