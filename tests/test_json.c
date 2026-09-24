/**
 * @file tests/test_json.c
 * @brief JSON 核心库单元测试：覆盖正常输入、边界输入与错误输入。
 *
 * 使用极简断言框架，不依赖任何第三方库。
 * 若以 -DJSON_TEST_WITH_MEM_HOOK 编译并链接 mem_hook.c（配 -Wl,--wrap=malloc 等），
 * 还会统计分配与释放次数，检测内存泄漏。
 */

#include "../json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(JSON_TEST_WITH_MEM_HOOK)
void mem_hook_start(void);
void mem_hook_report(void);
#endif

/* ======================== 极简断言框架 ======================== */

static int g_checks = 0;
static int g_failed = 0;

static void section(const char* name) {
    printf("\n[ 用例 ] %s\n", name);
}

static void check_true(const char* what, bool ok) {
    g_checks++;
    if (!ok) {
        g_failed++;
        printf("  [失败] %s\n", what);
    }
}

static void check_str(const char* what, const char* expected, const char* actual) {
    g_checks++;
    if (!actual || strcmp(expected, actual) != 0) {
        g_failed++;
        printf("  [失败] %s\n         期望：%s\n         实际：%s\n",
               what, expected, actual ? actual : "(NULL)");
    }
}

static void check_int(const char* what, long long expected, long long actual) {
    g_checks++;
    if (expected != actual) {
        g_failed++;
        printf("  [失败] %s\n         期望：%lld\n         实际：%lld\n", what, expected, actual);
    }
}

static void check_err(const char* what, JsonError expected, JsonError actual) {
    g_checks++;
    if (expected != actual) {
        g_failed++;
        printf("  [失败] %s\n         期望：%s(%d)\n         实际：%s(%d)\n",
               what, json_strerror(expected), (int)expected,
               json_strerror(actual), (int)actual);
    }
}

/* ======================== 测试用例 ======================== */

static void test_validate_normal(void) {
    section("校验：合法 JSON（数组、嵌套对象、null、空白、转义）");

    check_err("空对象 {}", JSON_OK, json_validate("{}", NULL));
    check_err("空对象带空格 { }", JSON_OK, json_validate("{ }", NULL));
    check_err("空数组 []", JSON_OK, json_validate("[]", NULL));
    check_err("普通对象", JSON_OK, json_validate("{\"a\":1}", NULL));
    check_err("前后空白", JSON_OK, json_validate("  { \"a\" : 1 }  ", NULL));
    check_err("嵌套对象+数组+null", JSON_OK, json_validate("{\"a\":[1,2,{\"b\":null}]}", NULL));
    check_err("三个字面量", JSON_OK, json_validate("{\"a\":true,\"b\":false,\"c\":null}", NULL));
    check_err("根字符串", JSON_OK, json_validate("\"hello\"", NULL));
    check_err("根数字", JSON_OK, json_validate("-1.5e-3", NULL));
    check_err("空键名", JSON_OK, json_validate("{\"\":1}", NULL));
    check_err("Unicode 转义", JSON_OK, json_validate("{\"a\":\"\\u4e2d\\u6587\"}", NULL));
    check_err("代理对（emoji）", JSON_OK, json_validate("{\"a\":\"\\ud83d\\ude00\"}", NULL));
    check_err("指数与普通数字", JSON_OK, json_validate("{\"a\":1e3,\"b\":-0.5,\"c\":123456789}", NULL));
    check_err("字符串内转义引号", JSON_OK, json_validate("{\"a\":\"x\\\"y\"}", NULL));
}

static void test_validate_invalid(void) {
    section("校验：非法 JSON（结构、数字、转义、字面量、控制字符）");

    static const struct {
        const char* json;
        JsonError   expect;
        const char* what;
    } cases[] = {
        { "",                    JSON_ERR_EMPTY,               "空串" },
        { "   ",                 JSON_ERR_EMPTY,               "只有空白字符" },
        { "{",                   JSON_ERR_TOO_SHORT,           "长度不足 2 个字符" },
        { "x",                   JSON_ERR_TOO_SHORT,           "单个字符" },
        { "{a:1}",               JSON_ERR_EXPECT_KEY,          "键没有加引号" },
        { "{:1}",                JSON_ERR_EXPECT_KEY,          "缺少键" },
        { "{\"a\" 1}",           JSON_ERR_EXPECT_COLON,        "键之后缺少冒号" },
        { "{\"a\":}",            JSON_ERR_EXPECT_VALUE,        "缺少值" },
        { "{\"a\"::1}",          JSON_ERR_EXPECT_VALUE,        "多余冒号" },
        { "{\"a\":1,}",          JSON_ERR_EXPECT_KEY,          "多余尾逗号" },
        { "{\"a\":1",            JSON_ERR_EXPECT_COMMA_OR_END, "缺少右花括号" },
        { "[1,]",                JSON_ERR_EXPECT_VALUE,        "数组尾逗号" },
        { "[1 2]",               JSON_ERR_EXPECT_COMMA_OR_END, "数组元素之间缺少逗号" },
        { "{\"a\":01}",          JSON_ERR_INVALID_NUMBER,      "数字前导零" },
        { "{\"a\":1.}",          JSON_ERR_INVALID_NUMBER,      "小数点后没有数字" },
        { "{\"a\":1e}",          JSON_ERR_INVALID_NUMBER,      "指数部分缺少数字" },
        { "{\"a\":.5}",          JSON_ERR_EXPECT_VALUE,        "小数点开头" },
        { "{\"a\":+1}",          JSON_ERR_EXPECT_VALUE,        "正号开头" },
        { "{\"a\":1e400}",       JSON_ERR_INVALID_NUMBER,      "浮点数溢出" },
        { "{\"a\":\"x}",         JSON_ERR_UNTERMINATED_STRING, "字符串未闭合" },
        { "{\"a\":\"\\q\"}",     JSON_ERR_INVALID_ESCAPE,      "非法转义序列" },
        { "{\"a\":\"\\u12\"}",   JSON_ERR_INVALID_ESCAPE,      "\\u 位数不足" },
        { "{\"a\":\"\\uZZZZ\"}", JSON_ERR_INVALID_ESCAPE,      "\\u 含非十六进制字符" },
        { "{\"a\":\"\\ud800\"}", JSON_ERR_INVALID_ESCAPE,      "孤立的高代理" },
        { "{\"a\":\"\\udc00\"}", JSON_ERR_INVALID_ESCAPE,      "孤立的低代理" },
        { "{\"a\":nul}",         JSON_ERR_INVALID_LITERAL,     "字面量拼写错误" },
        { "tru",                 JSON_ERR_INVALID_LITERAL,     "根字面量拼写错误" },
        { "{\"a\":trueX}",       JSON_ERR_EXPECT_COMMA_OR_END, "字面量之后多出字符" },
        { "{\"a\":1}x",          JSON_ERR_TRAILING_GARBAGE,    "对象之后有多余内容" },
        { "{\"a\":1},{}",        JSON_ERR_TRAILING_GARBAGE,    "两个对象连写" },
        { "{\"a\":\"x\001y\"}",  JSON_ERR_INVALID_CONTROL_CHAR,"字符串内出现未转义控制字符" },
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        check_err(cases[i].what, cases[i].expect, json_validate(cases[i].json, NULL));
    }

    check_err("NULL 输入", JSON_ERR_NULL_INPUT, json_validate(NULL, NULL));
}

static void test_error_detail(void) {
    section("校验：错误枚举 + 可读错误信息 + 出错位置");

    JsonErrorInfo info;

    check_err("缺少冒号", JSON_ERR_EXPECT_COLON, json_validate("{\"a\" 1}", &info));
    check_int("出错位置", 5, (long long)info.position);
    check_true("错误信息包含可读描述", strstr(info.message, "键之后缺少冒号") != NULL);

    check_err("非法转义", JSON_ERR_INVALID_ESCAPE, json_validate("{\"a\":\"\\q\"}", &info));
    check_true("错误信息包含可读描述 2", strstr(info.message, "非法的转义序列") != NULL);

    check_str("错误码描述（内存）", "内存分配失败", json_strerror(JSON_ERR_MEMORY));
    check_str("错误码描述（成功）", "校验通过", json_strerror(JSON_OK));
}

static void test_parse_structure(void) {
    section("解析：嵌套对象 / 数组 / null");

    JsonObject* obj = json_change("{\"outer\":{\"inner\":[1,2,3],\"flag\":true},\"nil\":null}");
    check_true("解析嵌套对象成功", obj != NULL);
    if (!obj) return;

    JsonPair* outer = json_find_by_key(obj, "outer");
    check_true("找到 outer", outer != NULL);
    check_int("outer 是嵌套对象", JSON_OBJECT, outer->type);

    JsonPair* inner = json_find_by_key(outer->value.obj, "inner");
    check_true("找到 inner", inner != NULL);
    check_int("inner 是数组", JSON_ARRAY, inner->type);
    check_int("数组元素个数", 3, inner->value.arr->count);
    check_int("数组元素取值", 2, inner->value.arr->items[1].value.i);

    JsonPair* nil = json_find_by_key(obj, "nil");
    check_int("null 类型", JSON_NULL, nil->type);

    char* text = json_dump(obj, false);
    check_str("嵌套结构紧凑输出",
              "{\"outer\": {\"inner\": [1, 2, 3 ], \"flag\": true }, \"nil\": null }", text);
    free(text);

    json_free(obj);
}

static void test_escapes(void) {
    section("解析：转义字符与 Unicode");

    JsonObject* obj = json_change("{\"s\":\"a\\\"b\\\\c\\n\\t\\/\\u0041\\u4e2d\\ud83d\\ude00\"}");
    check_true("含转义的字符串解析成功", obj != NULL);
    if (!obj) return;

    JsonPair* pair = json_find_by_key(obj, "s");
    check_true("找到 s", pair != NULL);
    check_str("转义字符被正确解码", "a\"b\\c\n\t/A中😀", pair->value.str);

    char* text = json_dump(obj, false);
    check_str("再次输出时被正确转义", "{\"s\": \"a\\\"b\\\\c\\n\\t/A中😀\" }", text);
    free(text);

    json_free(obj);
}

static void test_numbers(void) {
    section("解析：数字类型判定与边界");

    JsonObject* obj = json_change("{\"i\":-12,\"f\":3.5,\"e\":1e3,\"big\":4294967296}");
    check_true("数字对象解析成功", obj != NULL);
    if (!obj) return;

    check_int("整数类型", JSON_INT, json_find_by_key(obj, "i")->type);
    check_int("浮点类型", JSON_FLOAT, json_find_by_key(obj, "f")->type);
    check_int("指数也按浮点保存", JSON_FLOAT, json_find_by_key(obj, "e")->type);
    check_int("超出 int 范围时退回浮点", JSON_FLOAT, json_find_by_key(obj, "big")->type);

    char* text = json_dump(obj, false);
    check_str("数字输出格式", "{\"i\": -12, \"f\": 3.5, \"e\": 1000, \"big\": 4.29497e+09 }", text);
    free(text);

    json_free(obj);
}

static void test_dump_format(void) {
    section("输出：紧凑 / 美化 / 空容器 / 嵌套缩进");

    JsonObject* obj = json_create();
    json_add_pair(obj, "name", JSON_STRING, "Alice");
    json_add_pair(obj, "age", JSON_INT, 20);

    char* compact = json_dump(obj, false);
    check_str("紧凑格式与旧版本逐字节一致（含尾随空格）",
              "{\"name\": \"Alice\", \"age\": 20 }", compact);
    free(compact);

    char* pretty = json_dump(obj, true);
    check_str("美化格式与旧版本逐字节一致",
              "{\n    \"name\": \"Alice\",\n    \"age\": 20\n}", pretty);
    free(pretty);

    json_free(obj);

    JsonObject* empty = json_create();
    compact = json_dump(empty, false);
    check_str("空对象紧凑输出", "{}", compact);
    free(compact);
    compact = json_dump(empty, true);
    check_str("空对象美化输出", "{}", compact);
    free(compact);
    json_free(empty);

    JsonObject* inner = json_create();
    json_add_pair(inner, "b", JSON_INT, 1);
    JsonObject* outer = json_create();
    json_add_pair(outer, "a", JSON_OBJECT, inner);

    compact = json_dump(outer, false);
    check_str("嵌套对象紧凑输出", "{\"a\": {\"b\": 1 } }", compact);
    free(compact);
    compact = json_dump(outer, true);
    check_str("嵌套对象美化缩进", "{\n    \"a\": {\n        \"b\": 1\n    }\n}", compact);
    free(compact);
    json_free(outer);   /* inner 由 outer 递归释放 */

    JsonValueArray* arr = json_array_create();
    json_array_add(arr, JSON_INT, 1);
    json_array_add(arr, JSON_INT, 2);
    json_array_add(arr, JSON_STRING, "x");

    JsonObject* holder = json_create();
    json_add_pair(holder, "list", JSON_ARRAY, arr);

    compact = json_dump(holder, false);
    check_str("数组紧凑输出", "{\"list\": [1, 2, \"x\" ] }", compact);
    free(compact);
    compact = json_dump(holder, true);
    check_str("数组美化输出", "{\n    \"list\": [\n        1,\n        2,\n        \"x\"\n    ]\n}", compact);
    free(compact);
    json_free(holder);

    JsonValueArray* empty_arr = json_array_create();
    JsonObject* holder2 = json_create();
    json_add_pair(holder2, "e", JSON_ARRAY, empty_arr);
    compact = json_dump(holder2, false);
    check_str("空数组输出", "{\"e\": [] }", compact);
    free(compact);
    json_free(holder2);
}

static void test_assemble(void) {
    section("组装：7 种类型、重复键、NULL 入参");

    JsonObject* obj = json_create();
    check_true("创建对象成功", obj != NULL);
    if (!obj) return;

    check_err("添加字符串", JSON_OK, json_add_pair(obj, "s", JSON_STRING, "text"));
    check_err("添加整数", JSON_OK, json_add_pair(obj, "i", JSON_INT, -3));
    check_err("添加浮点数", JSON_OK, json_add_pair(obj, "f", JSON_FLOAT, 2.5));
    check_err("添加布尔值", JSON_OK, json_add_pair(obj, "b", JSON_BOOL, 1));
    check_err("添加 null", JSON_OK, json_add_pair(obj, "n", JSON_NULL));

    JsonValueArray* arr = json_array_create();
    check_err("添加数组元素", JSON_OK, json_array_add(arr, JSON_INT, 7));
    check_err("添加数组", JSON_OK, json_add_pair(obj, "arr", JSON_ARRAY, arr));

    JsonObject* child = json_create();
    json_add_pair(child, "deep", JSON_BOOL, 0);
    check_err("添加嵌套对象", JSON_OK, json_add_pair(obj, "child", JSON_OBJECT, child));

    check_int("键值对数量", 7, obj->count);

    char* text = json_dump(obj, false);
    check_str("组装结果输出",
              "{\"s\": \"text\", \"i\": -3, \"f\": 2.5, \"b\": true, "
              "\"n\": null, \"arr\": [7 ], \"child\": {\"deep\": false } }", text);
    free(text);

    JsonPair* pair = json_find_by_key(obj, "s");
    char* value_text = json_value_dump(pair, false);
    check_str("单个值输出", "\"text\"", value_text);
    free(value_text);

    /* 边界：NULL 入参不得产生脏数据 */
    check_err("NULL 键名", JSON_ERR_NULL_INPUT, json_add_pair(obj, NULL, JSON_INT, 1));
    check_err("NULL 对象", JSON_ERR_NULL_INPUT, json_add_pair(NULL, "k", JSON_INT, 1));
    check_err("NULL 字符串值", JSON_ERR_NULL_INPUT, json_add_pair(obj, "s2", JSON_STRING, NULL));
    check_int("失败后数据未被污染", 7, obj->count);

    /* 重复键：保留先出现的值 */
    check_err("重复键被拒绝", JSON_ERR_DUPLICATE_KEY, json_add_pair(obj, "i", JSON_INT, 99));
    check_int("重复键数量不变", 7, obj->count);
    check_int("重复键保留先出现的值", -3, json_find_by_key(obj, "i")->value.i);

    check_true("json_key_exists 命中", json_key_exists(obj, "s"));
    check_true("json_key_exists 未命中", !json_key_exists(obj, "nobody"));

    json_free(obj);
}

static void test_find(void) {
    section("查询：按键 / 按值");

    JsonObject* obj = json_change("{\"name\":\"Alice\",\"age\":20,\"score\":92.5,\"ok\":true,\"nil\":null,\"list\":[1,2]}");
    check_true("查询用对象解析成功", obj != NULL);
    if (!obj) return;

    check_true("按键命中", json_find_by_key(obj, "name") != NULL);
    check_true("按键未命中", json_find_by_key(obj, "nobody") == NULL);
    check_true("按值命中字符串", json_find_by_value(obj, "Alice") != NULL);
    check_true("按值命中整数", json_find_by_value(obj, "20") != NULL);
    check_true("按值命中浮点数", json_find_by_value(obj, "92.5") != NULL);
    check_true("按值命中布尔值", json_find_by_value(obj, "true") != NULL);
    check_true("按值命中 null", json_find_by_value(obj, "null") != NULL);
    check_true("按值命中数组（紧凑文本）", json_find_by_value(obj, "[1, 2 ]") != NULL);
    check_true("按值未命中", json_find_by_value(obj, "Bob") == NULL);
    check_true("同值多个时返回第一个", json_find_by_value(obj, "true") == json_find_by_key(obj, "ok"));

    json_free(obj);
}

static void test_duplicate_key(void) {
    section("重复键：校验警告 + 解析保留先出现的值");

    JsonErrorInfo info;
    check_err("校验返回重复键警告", JSON_ERR_DUPLICATE_KEY, json_validate("{\"a\":1,\"a\":2}", &info));

    JsonObject* obj = json_change("{\"a\":1,\"b\":2,\"a\":3}");
    check_true("重复键对象仍可解析", obj != NULL);
    if (!obj) return;

    check_int("重复键只保留一个", 2, obj->count);
    check_int("保留先出现的值", 1, json_find_by_key(obj, "a")->value.i);
    json_free(obj);

    JsonObject* obj2 = json_change("{\"a\":{\"x\":1},\"a\":{\"x\":2}}");
    check_true("嵌套值重复键可解析", obj2 != NULL);
    check_int("嵌套值重复键保留先出现者", 1,
              json_find_by_key(json_find_by_key(obj2, "a")->value.obj, "x")->value.i);
    json_free(obj2);
}

static void test_long_input(void) {
    section("边界：超长输入（旧版本受 1024 字符限制）");

    const size_t n = 100000;
    char* json = (char*)malloc(n + 16);
    check_true("分配长输入缓冲", json != NULL);
    if (!json) return;

    memcpy(json, "{\"k\":\"", 6);
    memset(json + 6, 'a', n);
    json[6 + n] = '"';
    json[7 + n] = '}';
    json[8 + n] = '\0';

    check_err("10 万字符字符串校验", JSON_OK, json_validate(json, NULL));

    JsonObject* obj = json_change(json);
    check_true("10 万字符字符串解析", obj != NULL);
    if (obj) {
        JsonPair* pair = json_find_by_key(obj, "k");
        check_true("长字符串内容完整", pair != NULL && pair->value.str != NULL &&
                    strlen(pair->value.str) == n);

        char* text = json_dump(obj, false);
        check_true("长字符串可以再次输出", text != NULL && strlen(text) == n + 10);
        free(text);

        json_free(obj);
    }
    free(json);

    /* 超长键名：旧版本 key[256] 会越界写 */
    const size_t kn = 5000;
    char* json2 = (char*)malloc(kn + 16);
    check_true("分配超长键名缓冲", json2 != NULL);
    if (json2) {
        memcpy(json2, "{\"", 2);
        memset(json2 + 2, 'k', kn);
        json2[2 + kn] = '"';
        json2[3 + kn] = ':';
        json2[4 + kn] = '1';
        json2[5 + kn] = '}';
        json2[6 + kn] = '\0';

        check_err("超长键名校验", JSON_OK, json_validate(json2, NULL));

        JsonObject* obj2 = json_change(json2);
        check_true("超长键名解析完整",
                   obj2 != NULL && obj2->count == 1 && strlen(obj2->pairs[0].key) == kn);
        json_free(obj2);
        free(json2);
    }

    /* 超长数字串：旧版本 strncpy 不判长、atoi 溢出 */
    const size_t dn = 5000;
    char* json3 = (char*)malloc(dn + 16);
    check_true("分配超长数字缓冲", json3 != NULL);
    if (json3) {
        memcpy(json3, "{\"n\":", 5);
        memset(json3 + 5, '9', dn);
        json3[5 + dn] = '}';
        json3[6 + dn] = '\0';
        check_err("超长数字按范围检查拒绝", JSON_ERR_INVALID_NUMBER, json_validate(json3, NULL));
        free(json3);
    }

    /* 大量键值对：验证动态数组扩容 */
    size_t cap = 64 * 1024;
    char* json4 = (char*)malloc(cap);
    check_true("分配多键缓冲", json4 != NULL);
    if (json4) {
        size_t pos = 0;
        pos += (size_t)snprintf(json4 + pos, cap - pos, "{");
        for (int i = 0; i < 2000; i++) {
            pos += (size_t)snprintf(json4 + pos, cap - pos, "%s\"k%d\":%d", i ? "," : "", i, i);
        }
        snprintf(json4 + pos, cap - pos, "}");

        check_err("2000 个键值对校验", JSON_OK, json_validate(json4, NULL));

        JsonObject* obj3 = json_change(json4);
        check_int("2000 个键值对全部解析", 2000, obj3 ? obj3->count : -1);
        check_int("扩容后取值正确", 1999, obj3 ? json_find_by_key(obj3, "k1999")->value.i : -1);
        json_free(obj3);
        free(json4);
    }
}

/* 生成 depth 层嵌套数组：[ [ ... 1 ... ] ] */
static char* make_nested_arrays(int depth, const char* innermost) {
    size_t m = strlen(innermost);
    size_t n = (size_t)depth * 2 + m + 1;
    char* text = (char*)malloc(n);
    if (!text) return NULL;

    size_t pos = 0;
    for (int i = 0; i < depth; i++) text[pos++] = '[';
    memcpy(text + pos, innermost, m);
    pos += m;
    for (int i = 0; i < depth; i++) text[pos++] = ']';
    text[pos] = '\0';
    return text;
}

static void test_deep_nesting(void) {
    section("边界：深层嵌套与深度上限");

    char* deep_ok = make_nested_arrays(120, "1");
    check_true("分配 120 层嵌套文本", deep_ok != NULL);
    if (deep_ok) {
        check_err("120 层嵌套合法", JSON_OK, json_validate(deep_ok, NULL));

        JsonPair root;
        check_err("120 层嵌套可解析", JSON_OK, json_parse_value(deep_ok, &root, NULL));
        json_free_pair(&root);
        free(deep_ok);
    }

    char* deep_bad = make_nested_arrays(140, "1");
    check_true("分配 140 层嵌套文本", deep_bad != NULL);
    if (deep_bad) {
        check_err("超过上限的嵌套被拒绝", JSON_ERR_TOO_DEEP, json_validate(deep_bad, NULL));
        free(deep_bad);
    }
}

static void test_api_robustness(void) {
    section("健壮性：NULL 入参与非对象根节点");

    check_true("json_dump(NULL) 返回 NULL", json_dump(NULL, false) == NULL);
    check_true("json_value_dump(NULL) 返回 NULL", json_value_dump(NULL, false) == NULL);
    json_free(NULL);            /* 不应崩溃 */
    json_array_free(NULL);      /* 不应崩溃 */
    json_free_pair(NULL);
    check_true("json_change(NULL) 返回 NULL", json_change(NULL) == NULL);
    check_true("json_find_by_key(NULL) 返回 NULL", json_find_by_key(NULL, "a") == NULL);
    check_true("json_find_by_value(NULL) 返回 NULL", json_find_by_value(NULL, "a") == NULL);
    check_err("校验 NULL 输入", JSON_ERR_NULL_INPUT, json_validate(NULL, NULL));

    JsonErrorInfo info;
    JsonObject* not_obj = json_change_ex("[1,2,3]", &info);
    check_true("json_change_ex 拒绝数组根节点", not_obj == NULL);
    check_err("非对象根错误码", JSON_ERR_NOT_OBJECT, info.code);
    check_true("非对象根错误信息可读", strstr(info.message, "根节点不是 JSON 对象") != NULL);

    JsonObject* empty = json_change("{}");
    check_true("空对象可解析", empty != NULL && empty->count == 0);
    json_free(empty);

    JsonPair scalar;
    check_err("json_parse_value 支持根数组", JSON_OK, json_parse_value("[1,2,3]", &scalar, NULL));
    check_int("根数组元素个数", 3, scalar.value.arr->count);
    json_free_pair(&scalar);
}

static void test_stability(void) {
    section("稳定性：反复解析/释放（配合内存检查发现泄漏）");

    const char* doc = "{\"a\":[1,2,{\"b\":null}],\"c\":\"text\",\"d\":true,\"e\":-1.25}";
    int ok = 0;

    for (int i = 0; i < 2000; i++) {
        JsonPair root;
        if (json_parse_value(doc, &root, NULL) == JSON_OK) {
            ok++;
            json_free_pair(&root);
        }
    }
    check_int("2000 次解析全部成功", 2000, ok);

    /* 错误输入反复解析：错误路径同样必须释放中间结果 */
    static const char* bad_docs[] = {
        "{\"a\":[1,2,3}",
        "{\"a\":{\"b\":1}",
        "{\"a\":\"unterminated",
        "{\"a\":[{\"b\":[1,2},3]}",
        "{\"a\":1,\"a\":[2,3}",
    };
    const int rounds = 500;
    const int per_round = (int)(sizeof(bad_docs) / sizeof(bad_docs[0]));
    int rejected = 0;

    for (int i = 0; i < rounds; i++) {
        for (int k = 0; k < per_round; k++) {
            JsonPair root;
            if (json_parse_value(bad_docs[k], &root, NULL) != JSON_OK) {
                rejected++;
            }
        }
    }
    check_int("非法输入全部被拒绝", (long long)rounds * per_round, rejected);
}

int main(void) {
    printf("========== JSON 核心库单元测试 ==========\n");

#if defined(JSON_TEST_WITH_MEM_HOOK)
    mem_hook_start();   /* 只统计测试期间的内存分配，排除运行库启动阶段 */
#endif

    test_validate_normal();
    test_validate_invalid();
    test_error_detail();
    test_parse_structure();
    test_escapes();
    test_numbers();
    test_dump_format();
    test_assemble();
    test_find();
    test_duplicate_key();
    test_long_input();
    test_deep_nesting();
    test_api_robustness();
    test_stability();

    printf("\n========== 测试汇总 ==========\n");
    printf("断言总数：%d\n", g_checks);
    printf("失败数量：%d\n", g_failed);

#if defined(JSON_TEST_WITH_MEM_HOOK)
    mem_hook_report();
#endif

    if (g_failed == 0) {
        printf("结果：全部通过\n");
        return 0;
    }

    printf("结果：存在失败用例\n");
    return 1;
}
