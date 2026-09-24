/**
 * @file json.c
 * @brief JSON 组装与解析核心库。
 *
 * 本文件是纯 C 标准库实现的 JSON 核心库，不包含任何 printf/scanf 交互逻辑：
 * 所有错误通过 JsonError 错误码与 JsonErrorInfo 详情上报，交互由 main.c 负责。
 * 支持对象、数组、嵌套对象、null 与转义字符，输入长度不再受固定缓冲区限制。
 */

#include "json.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <float.h>
#include <math.h>

/* ======================== 内部工具 ======================== */

/* 安全字符串复制：显式判空，避免 strdup 失败后继续使用 NULL（P1-3） */
static char* json_strdup(const char* s) {
    if (!s) return NULL;

    size_t len = strlen(s) + 1;
    char* copy = (char*)malloc(len);
    if (!copy) return NULL;

    memcpy(copy, s, len);
    return copy;
}

/* 严格按 JSON 规范判断空白字符（空格、制表符、换行、回车） */
static bool is_json_space(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

/* 动态字符串缓冲：打印与解析都依赖它，从而去掉固定长度限制（P1-2） */
typedef struct {
    char*  buf;    /* 缓冲区 */
    size_t len;    /* 当前长度 */
    size_t cap;    /* 当前容量 */
} StrBuf;

static void sb_init(StrBuf* sb) {
    sb->buf = NULL;
    sb->len = 0;
    sb->cap = 0;
}

/* 确保还能写入 extra 字节（含结尾 '\0'），容量按 2 倍增长 */
static bool sb_reserve(StrBuf* sb, size_t extra) {
    if (sb->len + extra + 1 <= sb->cap) return true;

    size_t cap = sb->cap > 0 ? sb->cap : 64;
    while (cap < sb->len + extra + 1) {
        if (cap > (size_t)-1 / 2) return false;
        cap *= 2;
    }

    char* p = (char*)realloc(sb->buf, cap);
    if (!p) return false;

    sb->buf = p;
    sb->cap = cap;
    return true;
}

static bool sb_putc(StrBuf* sb, char c) {
    if (!sb_reserve(sb, 1)) return false;
    sb->buf[sb->len++] = c;
    sb->buf[sb->len] = '\0';
    return true;
}

static bool sb_write(StrBuf* sb, const char* s, size_t n) {
    if (n == 0) return true;
    if (!sb_reserve(sb, n)) return false;
    memcpy(sb->buf + sb->len, s, n);
    sb->len += n;
    sb->buf[sb->len] = '\0';
    return true;
}

static bool sb_puts(StrBuf* sb, const char* s) {
    return sb_write(sb, s, strlen(s));
}

/* 按长度写入缩进（美化格式每级 4 个空格） */
static bool sb_indent(StrBuf* sb, int level) {
    for (int i = 0; i < level * 4; i++) {
        if (!sb_putc(sb, ' ')) return false;
    }
    return true;
}

static bool sb_printf(StrBuf* sb, const char* fmt, ...) {
    char small[64];
    va_list args;

    va_start(args, fmt);
    int n = vsnprintf(small, sizeof(small), fmt, args);
    va_end(args);
    if (n < 0) return false;

    if ((size_t)n < sizeof(small)) {
        return sb_write(sb, small, (size_t)n);
    }

    char* big = (char*)malloc((size_t)n + 1);
    if (!big) return false;

    va_start(args, fmt);
    vsnprintf(big, (size_t)n + 1, fmt, args);
    va_end(args);

    bool ok = sb_write(sb, big, (size_t)n);
    free(big);
    return ok;
}

/* 取出结果并重置缓冲（即使没有写入内容也返回可用字符串） */
static char* sb_detach(StrBuf* sb) {
    if (!sb->buf) {
        char* empty = (char*)malloc(1);
        if (!empty) return NULL;
        empty[0] = '\0';
        return empty;
    }

    char* out = sb->buf;
    sb->buf = NULL;
    sb->len = 0;
    sb->cap = 0;
    return out;
}

/* 分配失败时安全释放缓冲 */
static void sb_discard(StrBuf* sb) {
    free(sb->buf);
    sb->buf = NULL;
    sb->len = 0;
    sb->cap = 0;
}

/* ======================== 动态数组扩容 ======================== */

/* 对象扩容：realloc 失败时保持原容量，避免“容量与实配不符”的脏状态（P1-3） */
static JsonError object_grow(JsonObject* obj) {
    int cap = obj->capacity > 0 ? obj->capacity * 2 : 4;
    if (cap < 0 || (size_t)cap > (size_t)-1 / sizeof(JsonPair)) return JSON_ERR_MEMORY;

    JsonPair* grown = (JsonPair*)realloc(obj->pairs, sizeof(JsonPair) * (size_t)cap);
    if (!grown) return JSON_ERR_MEMORY;

    obj->pairs = grown;
    obj->capacity = cap;
    return JSON_OK;
}

/* 数组扩容：规则同对象 */
static JsonError array_grow(JsonValueArray* arr) {
    int cap = arr->capacity > 0 ? arr->capacity * 2 : 4;
    if (cap < 0 || (size_t)cap > (size_t)-1 / sizeof(JsonPair)) return JSON_ERR_MEMORY;

    JsonPair* grown = (JsonPair*)realloc(arr->items, sizeof(JsonPair) * (size_t)cap);
    if (!grown) return JSON_ERR_MEMORY;

    arr->items = grown;
    arr->capacity = cap;
    return JSON_OK;
}

/* ======================== 内存释放 ======================== */

/* 释放值本体（不含键名），嵌套结构递归释放 */
static void free_value(JsonPair* pair) {
    switch (pair->type) {
        case JSON_STRING:
            free(pair->value.str);
            pair->value.str = NULL;
            break;
        case JSON_ARRAY:
            json_array_free(pair->value.arr);
            pair->value.arr = NULL;
            break;
        case JSON_OBJECT:
            json_free(pair->value.obj);
            pair->value.obj = NULL;
            break;
        default:
            break;
    }
}

void json_free_pair(JsonPair* pair) {
    if (!pair) return;

    free(pair->key);
    pair->key = NULL;
    free_value(pair);
    pair->type = JSON_NULL;
    pair->value.i = 0;
}

void json_free(JsonObject* obj) {
    if (!obj) return;

    for (int i = 0; i < obj->count; i++) {
        json_free_pair(&obj->pairs[i]);
    }

    free(obj->pairs);
    free(obj);
}

void json_array_free(JsonValueArray* arr) {
    if (!arr) return;

    for (int i = 0; i < arr->count; i++) {
        json_free_pair(&arr->items[i]);
    }

    free(arr->items);
    free(arr);
}

/* ======================== 创建与添加 ======================== */

JsonObject* json_create(void) {
    JsonObject* obj = (JsonObject*)malloc(sizeof(JsonObject));
    if (!obj) return NULL;

    obj->capacity = 4;
    obj->count = 0;
    obj->pairs = (JsonPair*)malloc(sizeof(JsonPair) * obj->capacity);

    if (!obj->pairs) {
        free(obj);
        return NULL;
    }

    return obj;
}

JsonValueArray* json_array_create(void) {
    JsonValueArray* arr = (JsonValueArray*)malloc(sizeof(JsonValueArray));
    if (!arr) return NULL;

    arr->capacity = 4;
    arr->count = 0;
    arr->items = (JsonPair*)malloc(sizeof(JsonPair) * arr->capacity);

    if (!arr->items) {
        free(arr);
        return NULL;
    }

    return arr;
}

bool json_key_exists(const JsonObject* obj, const char* key) {
    if (!obj || !key) return false;

    for (int i = 0; i < obj->count; i++) {
        if (obj->pairs[i].key && strcmp(obj->pairs[i].key, key) == 0) {
            return true;
        }
    }

    return false;
}

JsonError json_add_pair(JsonObject* obj, const char* key, JsonType type, ...){
    if (!obj || !key) return JSON_ERR_NULL_INPUT;

    /* 重复键检测（P1-3）：保留先出现的键，本次不添加 */
    if (json_key_exists(obj, key)) return JSON_ERR_DUPLICATE_KEY;

    if (obj->count >= obj->capacity) {
        JsonError grow_err = object_grow(obj);
        if (grow_err != JSON_OK) return grow_err;
    }

    JsonPair* pair = &obj->pairs[obj->count];
    pair->key = json_strdup(key); //TODO strdup 深拷贝，在堆上新申请一块内存存储key，相当于malloc+strcpy
    if (!pair->key) return JSON_ERR_MEMORY;
    pair->type = type;

    va_list args;//可变参数列表
    va_start(args, type);//初始化可变参数列表，type是第一个固定参数

    JsonError err = JSON_OK;

    switch (type) {
        case JSON_STRING: {
            const char* str = va_arg(args, const char*);
            if (!str) {
                err = JSON_ERR_NULL_INPUT;
                break;
            }
            pair->value.str = json_strdup(str);
            if (!pair->value.str) err = JSON_ERR_MEMORY;
            break;
        }
        case JSON_INT:
            pair->value.i = va_arg(args, int);
            break;
        case JSON_FLOAT:
            pair->value.f = (float)va_arg(args, double); 
            break;
        case JSON_BOOL:
            pair->value.b = va_arg(args, int);
            break;
        case JSON_NULL:
            pair->value.i = 0;      /* null 没有负载 */
            break;
        case JSON_ARRAY:
            pair->value.arr = va_arg(args, JsonValueArray*);
            break;
        case JSON_OBJECT:
            pair->value.obj = va_arg(args, JsonObject*);
            break;
        default:
            err = JSON_ERR_UNEXPECTED_CHAR;
            break;
    }

    va_end(args);//结束可变参数列表

    if (err != JSON_OK) {
        free(pair->key);
        pair->key = NULL;
        pair->type = JSON_NULL;
        return err;
    }

    obj->count++;
    return JSON_OK;
}

JsonError json_array_add(JsonValueArray* arr, JsonType type, ...) {
    if (!arr) return JSON_ERR_NULL_INPUT;

    if (arr->count >= arr->capacity) {
        JsonError grow_err = array_grow(arr);
        if (grow_err != JSON_OK) return grow_err;
    }

    JsonPair* item = &arr->items[arr->count];
    item->key = NULL;       /* 数组元素没有键 */
    item->type = type;

    va_list args;
    va_start(args, type);

    JsonError err = JSON_OK;

    switch (type) {
        case JSON_STRING: {
            const char* str = va_arg(args, const char*);
            if (!str) {
                err = JSON_ERR_NULL_INPUT;
                break;
            }
            item->value.str = json_strdup(str);
            if (!item->value.str) err = JSON_ERR_MEMORY;
            break;
        }
        case JSON_INT:
            item->value.i = va_arg(args, int);
            break;
        case JSON_FLOAT:
            item->value.f = (float)va_arg(args, double);
            break;
        case JSON_BOOL:
            item->value.b = va_arg(args, int);
            break;
        case JSON_NULL:
            item->value.i = 0;
            break;
        case JSON_ARRAY:
            item->value.arr = va_arg(args, JsonValueArray*);
            break;
        case JSON_OBJECT:
            item->value.obj = va_arg(args, JsonObject*);
            break;
        default:
            err = JSON_ERR_UNEXPECTED_CHAR;
            break;
    }

    va_end(args);

    if (err != JSON_OK) {
        item->type = JSON_NULL;
        return err;
    }

    arr->count++;
    return JSON_OK;
}

/* ======================== 输出 ======================== */

/* 按 JSON 规则转义字符串内容（P2：完善转义字符） */
static bool dump_escaped(StrBuf* sb, const char* s) {
    if (!sb_putc(sb, '"')) return false;

    for (const unsigned char* p = (const unsigned char*)s; *p; p++) {
        switch (*p) {
            case '"':  if (!sb_puts(sb, "\\\"")) return false; break;
            case '\\': if (!sb_puts(sb, "\\\\")) return false; break;
            case '\b': if (!sb_puts(sb, "\\b")) return false; break;
            case '\f': if (!sb_puts(sb, "\\f")) return false; break;
            case '\n': if (!sb_puts(sb, "\\n")) return false; break;
            case '\r': if (!sb_puts(sb, "\\r")) return false; break;
            case '\t': if (!sb_puts(sb, "\\t")) return false; break;
            default:
                if (*p < 0x20) {
                    if (!sb_printf(sb, "\\u%04x", (unsigned)*p)) return false;
                } else {
                    if (!sb_putc(sb, (char)*p)) return false;
                }
                break;
        }
    }

    return sb_putc(sb, '"');
}

static bool dump_object(StrBuf* sb, const JsonObject* obj, int level, bool beautify);
static bool dump_array(StrBuf* sb, const JsonValueArray* arr, int level, bool beautify);

/* 递归输出一个值；level 表示“当前容器内部成员的缩进级别” */
static bool dump_value(StrBuf* sb, const JsonPair* pair, int level, bool beautify) {
    if (!pair) return false;

    switch (pair->type) {
        case JSON_STRING:
            return dump_escaped(sb, pair->value.str ? pair->value.str : "");
        case JSON_INT:
            return sb_printf(sb, "%d", pair->value.i);
        case JSON_FLOAT:
            return sb_printf(sb, "%g", pair->value.f);
        case JSON_BOOL:
            return sb_puts(sb, pair->value.b ? "true" : "false");
        case JSON_NULL:
            return sb_puts(sb, "null");
        case JSON_ARRAY:
            return dump_array(sb, pair->value.arr, level, beautify);
        case JSON_OBJECT:
            return dump_object(sb, pair->value.obj, level, beautify);
        default:
            return false;
    }
}

/*
 * 输出对象。紧凑格式与旧版本逐字节一致（含值后面的空格），
 * 美化格式为 4 空格缩进；空对象统一输出 {}。
 */
static bool dump_object(StrBuf* sb, const JsonObject* obj, int level, bool beautify) {
    if (!obj || obj->count <= 0) return sb_puts(sb, "{}");

    if (!sb_putc(sb, '{')) return false;
    if (beautify && !sb_putc(sb, '\n')) return false;

    for (int i = 0; i < obj->count; i++) {
        const JsonPair* pair = &obj->pairs[i];

        if (beautify && !sb_indent(sb, level)) return false;
        if (!dump_escaped(sb, pair->key ? pair->key : "")) return false;
        if (!sb_puts(sb, ": ")) return false;
        if (!dump_value(sb, pair, level + 1, beautify)) return false;
        if (i < obj->count - 1 && !sb_putc(sb, ',')) return false;

        if (beautify) {
            if (!sb_putc(sb, '\n')) return false;
        } else {
            if (!sb_putc(sb, ' ')) return false;
        }
    }

    if (beautify && !sb_indent(sb, level - 1)) return false;
    return sb_putc(sb, '}');
}

/* 输出数组，风格与对象保持一致（空数组统一输出 []） */
static bool dump_array(StrBuf* sb, const JsonValueArray* arr, int level, bool beautify) {
    if (!arr || arr->count <= 0) return sb_puts(sb, "[]");

    if (!sb_putc(sb, '[')) return false;
    if (beautify && !sb_putc(sb, '\n')) return false;

    for (int i = 0; i < arr->count; i++) {
        const JsonPair* item = &arr->items[i];

        if (beautify && !sb_indent(sb, level)) return false;
        if (!dump_value(sb, item, level + 1, beautify)) return false;
        if (i < arr->count - 1 && !sb_putc(sb, ',')) return false;

        if (beautify) {
            if (!sb_putc(sb, '\n')) return false;
        } else {
            if (!sb_putc(sb, ' ')) return false;
        }
    }

    if (beautify && !sb_indent(sb, level - 1)) return false;
    return sb_putc(sb, ']');
}

char* json_value_dump(const JsonPair* pair, bool beautify) {
    if (!pair) return NULL;

    StrBuf sb;
    sb_init(&sb);

    if (!dump_value(&sb, pair, 1, beautify)) {
        sb_discard(&sb);
        return NULL;
    }

    return sb_detach(&sb);
}

char* json_dump(const JsonObject* obj, bool beautify) {
    if (!obj) return NULL;

    JsonPair root;
    root.key = NULL;
    root.type = JSON_OBJECT;
    root.value.obj = (JsonObject*)obj;   /* 根节点只借用来做递归输出，不参与释放 */

    return json_value_dump(&root, beautify);
}

/* ======================== 查询 ======================== */

JsonPair* json_find_by_key(JsonObject* obj, const char* key) {
    if (!obj || !key) return NULL;

    for (int i = 0; i < obj->count; i++) {
        if (obj->pairs[i].key && strcmp(obj->pairs[i].key, key) == 0) {
            return &obj->pairs[i];
        }
    }

    return NULL;
}

/* 值的“纯文本”形式：字符串取内容本身，数组/对象取紧凑 JSON 文本 */
static char* value_to_text(const JsonPair* pair) {
    if (!pair) return NULL;

    switch (pair->type) {
        case JSON_STRING:
            return json_strdup(pair->value.str ? pair->value.str : "");
        case JSON_INT: {
            StrBuf sb;
            sb_init(&sb);
            if (!sb_printf(&sb, "%d", pair->value.i)) {
                sb_discard(&sb);
                return NULL;
            }
            return sb_detach(&sb);
        }
        case JSON_FLOAT: {
            StrBuf sb;
            sb_init(&sb);
            if (!sb_printf(&sb, "%g", pair->value.f)) {
                sb_discard(&sb);
                return NULL;
            }
            return sb_detach(&sb);
        }
        case JSON_BOOL:
            return json_strdup(pair->value.b ? "true" : "false");
        case JSON_NULL:
            return json_strdup("null");
        default:
            return json_value_dump(pair, false);   /* 数组/对象：紧凑 JSON 文本 */
    }
}

JsonPair* json_find_by_value(JsonObject* obj, const char* value_text) {
    if (!obj || !value_text) return NULL;

    for (int i = 0; i < obj->count; i++) {
        char* text = value_to_text(&obj->pairs[i]);
        if (!text) continue;

        bool matched = strcmp(text, value_text) == 0;
        free(text);

        if (matched) return &obj->pairs[i];
    }

    /* 上面已全部释放，这里保持旧版本“未找到返回 NULL”的行为 */
    return NULL;
}

/* ======================== 错误信息 ======================== */

const char* json_strerror(JsonError code) {
    switch (code) {
        case JSON_OK:                      return "校验通过";
        case JSON_ERR_NULL_INPUT:          return "输入指针为空";
        case JSON_ERR_EMPTY:               return "输入为空";
        case JSON_ERR_TOO_SHORT:           return "输入长度小于 2 个字符";
        case JSON_ERR_NOT_OBJECT:          return "根节点不是 JSON 对象";
        case JSON_ERR_EXPECT_KEY:          return "对象的键必须是字符串";
        case JSON_ERR_EXPECT_COLON:        return "键之后缺少冒号";
        case JSON_ERR_EXPECT_VALUE:        return "缺少值或值的类型非法";
        case JSON_ERR_EXPECT_COMMA_OR_END: return "成员之后应为逗号或结束符号";
        case JSON_ERR_UNEXPECTED_CHAR:     return "出现无法识别的字符";
        case JSON_ERR_UNTERMINATED_STRING: return "字符串缺少结束引号";
        case JSON_ERR_INVALID_ESCAPE:      return "非法的转义序列";
        case JSON_ERR_INVALID_CONTROL_CHAR:return "字符串中出现未转义的控制字符";
        case JSON_ERR_INVALID_NUMBER:      return "数字格式或取值范围非法";
        case JSON_ERR_INVALID_LITERAL:     return "字面量只能是 true/false/null";
        case JSON_ERR_TRAILING_GARBAGE:    return "JSON 值之后存在多余内容";
        case JSON_ERR_DUPLICATE_KEY:       return "存在重复键（保留先出现的值）";
        case JSON_ERR_TOO_DEEP:            return "嵌套层级超过上限";
        case JSON_ERR_MEMORY:              return "内存分配失败";
        default:                           return "未知错误";
    }
}

/* ======================== 解析器 ======================== */

typedef struct {
    const char* text;          /* 源文本 */
    size_t      pos;           /* 当前扫描位置 */
    size_t      len;           /* 源文本长度 */
    int         depth;         /* 当前嵌套深度 */
    bool        duplicate_key; /* 是否出现过重复键（警告） */
    JsonErrorInfo* err;        /* 错误详情输出，可为 NULL */
} Parser;

/* 记录第一个错误（解析遇到错误立即返回，因此只会被调用一次） */
static void parser_fail(Parser* ps, JsonError code, const char* detail) {
    if (!ps->err) return;

    ps->err->code = code;
    ps->err->position = ps->pos;

    if (detail && *detail) {
        snprintf(ps->err->message, sizeof(ps->err->message), "%s（位置 %llu：%s）",
                 json_strerror(code), (unsigned long long)ps->pos, detail);
    } else {
        snprintf(ps->err->message, sizeof(ps->err->message), "%s（位置 %llu）",
                 json_strerror(code), (unsigned long long)ps->pos);
    }
}

static void skip_ws(Parser* ps) {
    while (ps->pos < ps->len && is_json_space(ps->text[ps->pos])) {
        ps->pos++;
    }
}

/* 判断剩余文本是否以 word 开头（区分大小写） */
static bool match_word(Parser* ps, const char* word) {
    size_t n = strlen(word);
    if (ps->pos + n > ps->len) return false;
    if (strncmp(ps->text + ps->pos, word, n) != 0) return false;

    ps->pos += n;
    return true;
}

/* 解析 \uXXXX 中的 4 位十六进制数字 */
static JsonError parse_hex4(Parser* ps, unsigned* out) {
    if (ps->pos + 4 > ps->len) {
        parser_fail(ps, JSON_ERR_INVALID_ESCAPE, "\\u 转义缺少十六进制数字");
        return JSON_ERR_INVALID_ESCAPE;
    }

    unsigned value = 0;

    for (int i = 0; i < 4; i++) {
        char c = ps->text[ps->pos + i];
        unsigned digit;

        if (c >= '0' && c <= '9') digit = (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') digit = (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') digit = (unsigned)(c - 'A' + 10);
        else {
            ps->pos += (size_t)i;
            parser_fail(ps, JSON_ERR_INVALID_ESCAPE, "\\u 转义包含非十六进制字符");
            return JSON_ERR_INVALID_ESCAPE;
        }

        value = value * 16 + digit;
    }

    ps->pos += 4;
    *out = value;
    return JSON_OK;
}

/* 把 Unicode 码点编码为 UTF-8 写入缓冲 */
static bool sb_write_utf8(StrBuf* sb, unsigned code) {
    if (code < 0x80) {
        return sb_putc(sb, (char)code);
    }
    if (code < 0x800) {
        return sb_putc(sb, (char)(0xC0 | (code >> 6)))
            && sb_putc(sb, (char)(0x80 | (code & 0x3F)));
    }
    if (code < 0x10000) {
        return sb_putc(sb, (char)(0xE0 | (code >> 12)))
            && sb_putc(sb, (char)(0x80 | ((code >> 6) & 0x3F)))
            && sb_putc(sb, (char)(0x80 | (code & 0x3F)));
    }
    return sb_putc(sb, (char)(0xF0 | (code >> 18)))
        && sb_putc(sb, (char)(0x80 | ((code >> 12) & 0x3F)))
        && sb_putc(sb, (char)(0x80 | ((code >> 6) & 0x3F)))
        && sb_putc(sb, (char)(0x80 | (code & 0x3F)));
}

/* 解析字符串（含转义字符与 \uXXXX），返回堆内存字符串 */
static JsonError parse_string(Parser* ps, char** out) {
    StrBuf sb;
    sb_init(&sb);

    *out = NULL;
    ps->pos++;      /* 跳过开头的引号 */

    while (ps->pos < ps->len) {
        unsigned char c = (unsigned char)ps->text[ps->pos];

        if (c == '"') {
            ps->pos++;
            *out = sb_detach(&sb);
            if (!*out) {
                parser_fail(ps, JSON_ERR_MEMORY, NULL);
                return JSON_ERR_MEMORY;
            }
            return JSON_OK;
        }

        if (c == '\\') {
            ps->pos++;
            if (ps->pos >= ps->len) {
                sb_discard(&sb);
                parser_fail(ps, JSON_ERR_UNTERMINATED_STRING, "转义符之后缺少字符");
                return JSON_ERR_UNTERMINATED_STRING;
            }

            char esc = ps->text[ps->pos++];
            char decoded = 0;
            bool unicode = false;

            switch (esc) {
                case '"':  decoded = '"';  break;
                case '\\': decoded = '\\'; break;
                case '/':  decoded = '/';  break;
                case 'b':  decoded = '\b'; break;
                case 'f':  decoded = '\f'; break;
                case 'n':  decoded = '\n'; break;
                case 'r':  decoded = '\r'; break;
                case 't':  decoded = '\t'; break;
                case 'u':  unicode = true; break;
                default:
                    sb_discard(&sb);
                    parser_fail(ps, JSON_ERR_INVALID_ESCAPE, "只允许 \\\" \\\\ \\/ \\b \\f \\n \\r \\t \\uXXXX");
                    return JSON_ERR_INVALID_ESCAPE;
            }

            if (unicode) {
                unsigned code = 0;
                JsonError hex_err = parse_hex4(ps, &code);
                if (hex_err != JSON_OK) {
                    sb_discard(&sb);
                    return hex_err;
                }

                /* 代理对：\uD800-\uDBFF 必须紧跟 \uDC00-\uDFFF 的低代理 */
                if (code >= 0xD800 && code <= 0xDBFF) {
                    unsigned low = 0;
                    if (ps->pos + 1 < ps->len && ps->text[ps->pos] == '\\' && ps->text[ps->pos + 1] == 'u') {
                        ps->pos += 2;
                        hex_err = parse_hex4(ps, &low);
                        if (hex_err != JSON_OK) {
                            sb_discard(&sb);
                            return hex_err;
                        }
                    }
                    if (low < 0xDC00 || low > 0xDFFF) {
                        sb_discard(&sb);
                        parser_fail(ps, JSON_ERR_INVALID_ESCAPE, "高代理必须紧跟低代理");
                        return JSON_ERR_INVALID_ESCAPE;
                    }
                    code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                } else if (code >= 0xDC00 && code <= 0xDFFF) {
                    sb_discard(&sb);
                    parser_fail(ps, JSON_ERR_INVALID_ESCAPE, "低代理缺少前面的高代理");
                    return JSON_ERR_INVALID_ESCAPE;
                }

                if (!sb_write_utf8(&sb, code)) {
                    sb_discard(&sb);
                    parser_fail(ps, JSON_ERR_MEMORY, NULL);
                    return JSON_ERR_MEMORY;
                }
            } else if (!sb_putc(&sb, decoded)) {
                sb_discard(&sb);
                parser_fail(ps, JSON_ERR_MEMORY, NULL);
                return JSON_ERR_MEMORY;
            }

            continue;
        }

        /* 未转义的控制字符不符合 JSON 规范 */
        if (c < 0x20) {
            sb_discard(&sb);
            parser_fail(ps, JSON_ERR_INVALID_CONTROL_CHAR, "控制字符必须写成转义形式");
            return JSON_ERR_INVALID_CONTROL_CHAR;
        }

        if (!sb_putc(&sb, (char)c)) {
            sb_discard(&sb);
            parser_fail(ps, JSON_ERR_MEMORY, NULL);
            return JSON_ERR_MEMORY;
        }

        ps->pos++;
    }

    sb_discard(&sb);
    parser_fail(ps, JSON_ERR_UNTERMINATED_STRING, "字符串缺少结束引号");
    return JSON_ERR_UNTERMINATED_STRING;
}

/*
 * 解析数字，按 JSON 文法严格扫描：
 * -?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?
 * 整数超出 int 范围时退回浮点保存，避免旧版 atoi 的溢出未定义行为（P1-3）。
 */
static JsonError parse_number(Parser* ps, JsonPair* out) {
    size_t start = ps->pos;
    bool is_float = false;

    if (ps->pos < ps->len && ps->text[ps->pos] == '-') {
        ps->pos++;
    }

    if (ps->pos >= ps->len || !isdigit((unsigned char)ps->text[ps->pos])) {
        parser_fail(ps, JSON_ERR_INVALID_NUMBER, "缺少整数部分");
        return JSON_ERR_INVALID_NUMBER;
    }

    if (ps->text[ps->pos] == '0') {
        ps->pos++;
        if (ps->pos < ps->len && isdigit((unsigned char)ps->text[ps->pos])) {
            parser_fail(ps, JSON_ERR_INVALID_NUMBER, "整数部分不能有前导零");
            return JSON_ERR_INVALID_NUMBER;
        }
    } else {
        while (ps->pos < ps->len && isdigit((unsigned char)ps->text[ps->pos])) {
            ps->pos++;
        }
    }

    if (ps->pos < ps->len && ps->text[ps->pos] == '.') {
        is_float = true;
        ps->pos++;

        if (ps->pos >= ps->len || !isdigit((unsigned char)ps->text[ps->pos])) {
            parser_fail(ps, JSON_ERR_INVALID_NUMBER, "小数点之后必须有数字");
            return JSON_ERR_INVALID_NUMBER;
        }
        while (ps->pos < ps->len && isdigit((unsigned char)ps->text[ps->pos])) {
            ps->pos++;
        }
    }

    if (ps->pos < ps->len && (ps->text[ps->pos] == 'e' || ps->text[ps->pos] == 'E')) {
        is_float = true;
        ps->pos++;

        if (ps->pos < ps->len && (ps->text[ps->pos] == '+' || ps->text[ps->pos] == '-')) {
            ps->pos++;
        }

        if (ps->pos >= ps->len || !isdigit((unsigned char)ps->text[ps->pos])) {
            parser_fail(ps, JSON_ERR_INVALID_NUMBER, "指数部分必须有数字");
            return JSON_ERR_INVALID_NUMBER;
        }
        while (ps->pos < ps->len && isdigit((unsigned char)ps->text[ps->pos])) {
            ps->pos++;
        }
    }

    size_t n = ps->pos - start;
    char* literal = (char*)malloc(n + 1);
    if (!literal) {
        parser_fail(ps, JSON_ERR_MEMORY, NULL);
        return JSON_ERR_MEMORY;
    }
    memcpy(literal, ps->text + start, n);
    literal[n] = '\0';

    if (!is_float) {
        errno = 0;
        char* end = NULL;
        long value = strtol(literal, &end, 10);

        if (errno == 0 && end && *end == '\0' && value >= INT_MIN && value <= INT_MAX) {
            free(literal);
            out->type = JSON_INT;
            out->value.i = (int)value;
            return JSON_OK;
        }
        is_float = true;    /* 超出 int 范围：退回浮点保存 */
    }

    errno = 0;
    double value = strtod(literal, NULL);
    free(literal);

    if (errno == ERANGE || !isfinite(value)) {
        parser_fail(ps, JSON_ERR_INVALID_NUMBER, "数值超出可表示范围");
        return JSON_ERR_INVALID_NUMBER;
    }

    if (value > (double)FLT_MAX || value < -(double)FLT_MAX) {
        parser_fail(ps, JSON_ERR_INVALID_NUMBER, "数值超出 float 可表示范围");
        return JSON_ERR_INVALID_NUMBER;
    }

    out->type = JSON_FLOAT;
    out->value.f = (float)value;
    return JSON_OK;
}

static JsonError parse_value(Parser* ps, JsonPair* out);

/* 解析对象：'{' [成员 (',' 成员)*] '}' */
static JsonError parse_object(Parser* ps, JsonObject** out) {
    ps->pos++;      /* 跳过 '{' */
    ps->depth++;

    JsonObject* obj = json_create();
    if (!obj) {
        ps->depth--;
        parser_fail(ps, JSON_ERR_MEMORY, NULL);
        return JSON_ERR_MEMORY;
    }

    skip_ws(ps);

    /* 空对象 */
    if (ps->pos < ps->len && ps->text[ps->pos] == '}') {
        ps->pos++;
        ps->depth--;
        *out = obj;
        return JSON_OK;
    }

    while (true) {
        skip_ws(ps);

        if (ps->pos >= ps->len || ps->text[ps->pos] != '"') {
            json_free(obj);
            ps->depth--;
            parser_fail(ps, JSON_ERR_EXPECT_KEY, "对象的键必须是字符串");
            return JSON_ERR_EXPECT_KEY;
        }

        char* key = NULL;
        JsonError err = parse_string(ps, &key);
        if (err != JSON_OK) {
            json_free(obj);
            ps->depth--;
            return err;
        }

        skip_ws(ps);
        if (ps->pos >= ps->len || ps->text[ps->pos] != ':') {
            free(key);
            json_free(obj);
            ps->depth--;
            parser_fail(ps, JSON_ERR_EXPECT_COLON, "键之后缺少冒号");
            return JSON_ERR_EXPECT_COLON;
        }

        ps->pos++;      /* 跳过 ':' */
        skip_ws(ps);

        JsonPair value;
        memset(&value, 0, sizeof(value));
        value.type = JSON_NULL;

        err = parse_value(ps, &value);
        if (err != JSON_OK) {
            free(key);
            json_free(obj);
            ps->depth--;
            return err;
        }

        value.key = key;    /* 之后统一通过 json_free_pair 释放 */

        if (json_key_exists(obj, key)) {
            /* 重复键：保留先出现的值，本次跳过（P1-3） */
            ps->duplicate_key = true;
            json_free_pair(&value);
        } else {
            if (obj->count >= obj->capacity) {
                JsonError grow_err = object_grow(obj);
                if (grow_err != JSON_OK) {
                    json_free_pair(&value);
                    json_free(obj);
                    ps->depth--;
                    parser_fail(ps, JSON_ERR_MEMORY, NULL);
                    return JSON_ERR_MEMORY;
                }
            }
            obj->pairs[obj->count++] = value;
        }

        skip_ws(ps);

        if (ps->pos < ps->len && ps->text[ps->pos] == ',') {
            ps->pos++;
            continue;
        }

        if (ps->pos < ps->len && ps->text[ps->pos] == '}') {
            ps->pos++;
            ps->depth--;
            *out = obj;
            return JSON_OK;
        }

        json_free(obj);
        ps->depth--;
        parser_fail(ps, JSON_ERR_EXPECT_COMMA_OR_END, "对象成员之后应为 ',' 或 '}'");
        return JSON_ERR_EXPECT_COMMA_OR_END;
    }
}

/* 解析数组：'[' [元素 (',' 元素)*] ']' */
static JsonError parse_array(Parser* ps, JsonValueArray** out) {
    ps->pos++;      /* 跳过 '[' */
    ps->depth++;

    JsonValueArray* arr = json_array_create();
    if (!arr) {
        ps->depth--;
        parser_fail(ps, JSON_ERR_MEMORY, NULL);
        return JSON_ERR_MEMORY;
    }

    skip_ws(ps);

    /* 空数组 */
    if (ps->pos < ps->len && ps->text[ps->pos] == ']') {
        ps->pos++;
        ps->depth--;
        *out = arr;
        return JSON_OK;
    }

    while (true) {
        skip_ws(ps);

        JsonPair item;
        memset(&item, 0, sizeof(item));
        item.type = JSON_NULL;

        JsonError err = parse_value(ps, &item);
        if (err != JSON_OK) {
            json_array_free(arr);
            ps->depth--;
            return err;
        }

        if (arr->count >= arr->capacity) {
            JsonError grow_err = array_grow(arr);
            if (grow_err != JSON_OK) {
                json_free_pair(&item);
                json_array_free(arr);
                ps->depth--;
                parser_fail(ps, JSON_ERR_MEMORY, NULL);
                return JSON_ERR_MEMORY;
            }
        }
        arr->items[arr->count++] = item;

        skip_ws(ps);

        if (ps->pos < ps->len && ps->text[ps->pos] == ',') {
            ps->pos++;
            continue;
        }

        if (ps->pos < ps->len && ps->text[ps->pos] == ']') {
            ps->pos++;
            ps->depth--;
            *out = arr;
            return JSON_OK;
        }

        json_array_free(arr);
        ps->depth--;
        parser_fail(ps, JSON_ERR_EXPECT_COMMA_OR_END, "数组元素之后应为 ',' 或 ']'");
        return JSON_ERR_EXPECT_COMMA_OR_END;
    }
}

/* 解析任意值，按首字符分派 */
static JsonError parse_value(Parser* ps, JsonPair* out) {
    if (ps->depth >= JSON_MAX_DEPTH) {
        parser_fail(ps, JSON_ERR_TOO_DEEP, "嵌套层级超过上限");
        return JSON_ERR_TOO_DEEP;
    }

    if (ps->pos >= ps->len) {
        parser_fail(ps, JSON_ERR_EXPECT_VALUE, "缺少值");
        return JSON_ERR_EXPECT_VALUE;
    }

    char c = ps->text[ps->pos];

    switch (c) {
        case '"': {
            char* str = NULL;
            JsonError err = parse_string(ps, &str);
            if (err != JSON_OK) return err;
            out->type = JSON_STRING;
            out->value.str = str;
            return JSON_OK;
        }
        case '{': {
            JsonObject* obj = NULL;
            JsonError err = parse_object(ps, &obj);
            if (err != JSON_OK) return err;
            out->type = JSON_OBJECT;
            out->value.obj = obj;
            return JSON_OK;
        }
        case '[': {
            JsonValueArray* arr = NULL;
            JsonError err = parse_array(ps, &arr);
            if (err != JSON_OK) return err;
            out->type = JSON_ARRAY;
            out->value.arr = arr;
            return JSON_OK;
        }
        case 't':
            if (!match_word(ps, "true")) {
                parser_fail(ps, JSON_ERR_INVALID_LITERAL, "只允许 true/false/null");
                return JSON_ERR_INVALID_LITERAL;
            }
            out->type = JSON_BOOL;
            out->value.b = 1;
            return JSON_OK;
        case 'f':
            if (!match_word(ps, "false")) {
                parser_fail(ps, JSON_ERR_INVALID_LITERAL, "只允许 true/false/null");
                return JSON_ERR_INVALID_LITERAL;
            }
            out->type = JSON_BOOL;
            out->value.b = 0;
            return JSON_OK;
        case 'n':
            if (!match_word(ps, "null")) {
                parser_fail(ps, JSON_ERR_INVALID_LITERAL, "只允许 true/false/null");
                return JSON_ERR_INVALID_LITERAL;
            }
            out->type = JSON_NULL;
            out->value.i = 0;
            return JSON_OK;
        default:
            if (c == '-' || isdigit((unsigned char)c)) {
                return parse_number(ps, out);
            }
            parser_fail(ps, JSON_ERR_EXPECT_VALUE, "值只能以 \" { [ t f n 数字或 - 开头");
            return JSON_ERR_EXPECT_VALUE;
    }
}

JsonError json_parse_value(const char* json_str, JsonPair* out, JsonErrorInfo* err) {
    if (err) {
        err->code = JSON_OK;
        err->position = 0;
        err->message[0] = '\0';
    }

    if (out) {
        memset(out, 0, sizeof(*out));
        out->type = JSON_NULL;
    }

    if (!json_str || !out) {
        if (err) {
            err->code = JSON_ERR_NULL_INPUT;
            snprintf(err->message, sizeof(err->message), "%s", json_strerror(JSON_ERR_NULL_INPUT));
        }
        return JSON_ERR_NULL_INPUT;
    }

    Parser ps;
    ps.text = json_str;
    ps.pos = 0;
    ps.len = strlen(json_str);
    ps.depth = 0;
    ps.duplicate_key = false;
    ps.err = err;

    skip_ws(&ps);
    if (ps.pos >= ps.len) {
        parser_fail(&ps, JSON_ERR_EMPTY, "输入为空");
        return JSON_ERR_EMPTY;
    }

    JsonError result = parse_value(&ps, out);
    if (result != JSON_OK) {
        return result;
    }

    skip_ws(&ps);
    if (ps.pos != ps.len) {
        json_free_pair(out);
        parser_fail(&ps, JSON_ERR_TRAILING_GARBAGE, "值之后还有多余内容");
        return JSON_ERR_TRAILING_GARBAGE;
    }

    if (ps.duplicate_key) {
        /* 非致命警告：数据可用，但提示存在重复键 */
        if (err) {
            err->code = JSON_ERR_DUPLICATE_KEY;
            snprintf(err->message, sizeof(err->message), "%s", json_strerror(JSON_ERR_DUPLICATE_KEY));
        }
        return JSON_ERR_DUPLICATE_KEY;
    }

    return JSON_OK;
}

JsonError json_validate(const char* json_str, JsonErrorInfo* err) {
    if (err) {
        err->code = JSON_OK;
        err->position = 0;
        err->message[0] = '\0';
    }

    if (!json_str) {
        if (err) {
            err->code = JSON_ERR_NULL_INPUT;
            snprintf(err->message, sizeof(err->message), "%s", json_strerror(JSON_ERR_NULL_INPUT));
        }
        return JSON_ERR_NULL_INPUT;
    }

    if (json_str[0] == '\0') {
        /* 空串单独区分，给出更准确的“输入为空” */
        if (err) {
            err->code = JSON_ERR_EMPTY;
            err->position = 0;
            snprintf(err->message, sizeof(err->message), "%s", json_strerror(JSON_ERR_EMPTY));
        }
        return JSON_ERR_EMPTY;
    }

    if (strlen(json_str) < 2) {
        /* 保留旧版本“长度小于 2 个字符”的判定语义 */
        if (err) {
            err->code = JSON_ERR_TOO_SHORT;
            err->position = 0;
            snprintf(err->message, sizeof(err->message), "%s", json_strerror(JSON_ERR_TOO_SHORT));
        }
        return JSON_ERR_TOO_SHORT;
    }

    /*
     * 校验直接复用解析器：边解析边校验，成功后立即释放解析结果。
     * 这样“校验通过”与“解析成功”永远不会出现不一致。
     */
    JsonPair parsed;
    memset(&parsed, 0, sizeof(parsed));
    parsed.type = JSON_NULL;

    JsonError result = json_parse_value(json_str, &parsed, err);
    if (result == JSON_OK || result == JSON_ERR_DUPLICATE_KEY) {
        json_free_pair(&parsed);
    }

    return result;
}

JsonObject* json_change_ex(const char* json_str, JsonErrorInfo* err) {
    if (err) {
        err->code = JSON_OK;
        err->position = 0;
        err->message[0] = '\0';
    }

    if (!json_str) {
        if (err) {
            err->code = JSON_ERR_NULL_INPUT;
            snprintf(err->message, sizeof(err->message), "%s", json_strerror(JSON_ERR_NULL_INPUT));
        }
        return NULL;
    }

    if (json_str[0] == '\0') {
        if (err) {
            err->code = JSON_ERR_EMPTY;
            err->position = 0;
            snprintf(err->message, sizeof(err->message), "%s", json_strerror(JSON_ERR_EMPTY));
        }
        return NULL;
    }

    if (strlen(json_str) < 2) {
        if (err) {
            err->code = JSON_ERR_TOO_SHORT;
            err->position = 0;
            snprintf(err->message, sizeof(err->message), "%s", json_strerror(JSON_ERR_TOO_SHORT));
        }
        return NULL;
    }

    JsonPair parsed;
    memset(&parsed, 0, sizeof(parsed));
    parsed.type = JSON_NULL;

    JsonError result = json_parse_value(json_str, &parsed, err);
    if (result != JSON_OK && result != JSON_ERR_DUPLICATE_KEY) {
        return NULL;
    }

    if (parsed.type != JSON_OBJECT) {
        json_free_pair(&parsed);
        if (err) {
            err->code = JSON_ERR_NOT_OBJECT;
            snprintf(err->message, sizeof(err->message), "%s", json_strerror(JSON_ERR_NOT_OBJECT));
        }
        return NULL;
    }

    return parsed.value.obj;
}

JsonObject* json_change(const char* json_str) {
    return json_change_ex(json_str, NULL);
}
