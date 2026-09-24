#ifndef JSON_H
#define JSON_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>

/** 嵌套层级上限，超过则返回 JSON_ERR_TOO_DEEP，避免递归解析爆栈 */
#define JSON_MAX_DEPTH 128

typedef enum {
    JSON_STRING,   /* 字符串 */
    JSON_INT,      /* 整数 */
    JSON_FLOAT,    /* 浮点数 */
    JSON_BOOL,     /* 布尔值 */
    JSON_NULL,     /* null 字面量 */
    JSON_ARRAY,    /* 数组 */
    JSON_OBJECT    /* 嵌套对象 */
} JsonType;

/* 前向声明：值联合体需要保存指向对象/数组的指针，形成递归结构 */
typedef struct JsonObject JsonObject;
typedef struct JsonValueArray JsonValueArray;

typedef struct {
    char* key;          /* 键名；数组元素没有键，此时为 NULL */
    JsonType type;      /* 值类型 */
    union {
        char* str;              /* JSON_STRING */
        int    i;               /* JSON_INT */
        float  f;               /* JSON_FLOAT */
        int    b;               /* JSON_BOOL */
        JsonObject*     obj;    /* JSON_OBJECT：嵌套对象 */
        JsonValueArray* arr;    /* JSON_ARRAY：数组 */
    } value;
} JsonPair;

struct JsonObject {
    JsonPair* pairs;    /* 键值对动态数组 */
    int count;          /* 当前键值对数量 */
    int capacity;  // 动态数组容量（自动扩容）
};

/* 数组：元素复用 JsonPair（没有键），只使用 type/value 两个字段 */
struct JsonValueArray {
    JsonPair* items;    /* 元素动态数组 */
    int count;          /* 当前元素数量 */
    int capacity;       /* 动态数组容量（自动扩容） */
};

/**
 * @brief 校验/解析错误码。
 *
 * 用错误枚举取代旧版本 is_valid_json 的魔法返回码（10/0/1/2/5），
 * JSON_OK 表示成功，JSON_ERR_DUPLICATE_KEY 表示“语法合法但存在重复键”的警告，
 * 其余取值表示失败原因。
 */
typedef enum {
    JSON_OK = 0,                      /* 成功 */
    JSON_ERR_NULL_INPUT,              /* 入参指针为空 */
    JSON_ERR_EMPTY,                   /* 输入为空串或只有空白字符 */
    JSON_ERR_TOO_SHORT,               /* 输入长度小于 2 个字符（保留旧版语义） */
    JSON_ERR_NOT_OBJECT,              /* 根节点不是 JSON 对象 */
    JSON_ERR_EXPECT_KEY,              /* 对象的键必须是字符串 */
    JSON_ERR_EXPECT_COLON,            /* 键之后缺少冒号 */
    JSON_ERR_EXPECT_VALUE,            /* 缺少值 */
    JSON_ERR_EXPECT_COMMA_OR_END,     /* 成员之后应为逗号或结束符号 */
    JSON_ERR_UNEXPECTED_CHAR,         /* 出现无法识别的字符 */
    JSON_ERR_UNTERMINATED_STRING,     /* 字符串缺少结束引号 */
    JSON_ERR_INVALID_ESCAPE,          /* 非法转义序列 */
    JSON_ERR_INVALID_CONTROL_CHAR,    /* 字符串中出现未转义的控制字符 */
    JSON_ERR_INVALID_NUMBER,          /* 数字格式或取值范围非法 */
    JSON_ERR_INVALID_LITERAL,         /* 字面量不是 true/false/null */
    JSON_ERR_TRAILING_GARBAGE,        /* JSON 值之后存在多余内容 */
    JSON_ERR_DUPLICATE_KEY,           /* 存在重复键（非致命，保留先出现的值） */
    JSON_ERR_TOO_DEEP,                /* 嵌套层级超过 JSON_MAX_DEPTH */
    JSON_ERR_MEMORY                   /* 内存分配失败 */
} JsonError;

/** @brief 错误详情：错误码 + 出错位置 + 可读错误信息 */
typedef struct {
    JsonError code;         /* 错误码 */
    size_t   position;      /* 出错位置（0 起始的字节偏移） */
    char     message[192];  /* 可读错误信息（含位置描述） */
} JsonErrorInfo;

/* ============================ 错误信息 ============================ */

/**
 * @brief 把错误码转换为可读的中文描述。
 * @param code 错误码
 * @return 静态常量字符串，调用方不需要释放
 */
const char* json_strerror(JsonError code);

/**
 * @brief 校验一段 JSON 文本是否合法（支持对象、数组、null 等全部值类型）。
 * @param json_str 待校验文本
 * @param err      可为 NULL；非 NULL 时写入错误码、出错位置和可读信息
 * @return JSON_OK 合法；JSON_ERR_DUPLICATE_KEY 合法但存在重复键；其他值为不合法
 * @note 校验内部复用解析器，保证“校验通过”与“解析成功”永远一致。
 */
JsonError json_validate(const char* json_str, JsonErrorInfo* err);

/**
 * @brief 解析任意 JSON 文本（根节点可以是对象、数组或标量）。
 * @param json_str 待解析文本
 * @param out      输出参数，成功后保存解析结果（key 为 NULL）
 * @param err      可为 NULL；非 NULL 时写入错误详情
 * @return JSON_OK 成功；JSON_ERR_DUPLICATE_KEY 成功但有重复键；其他值为失败
 * @note 返回非 JSON_OK 时 out 不保存有效数据；失败前已分配的内存由本函数释放。
 *       返回 NULL 之外的成功值（含警告）时，调用方需要用 json_free_pair(out) 释放。
 */
JsonError json_parse_value(const char* json_str, JsonPair* out, JsonErrorInfo* err);

/* ============================ 对象操作 ============================ */

/**
 * @brief 创建一个空的 JSON 对象。
 * @return 新对象；内存不足时返回 NULL
 */
JsonObject* json_create(void);

/**
 * @brief 向对象添加一个键值对（可变参数按类型传入值）。
 * @param obj  目标对象
 * @param key  键名，不能为 NULL
 * @param type 值类型，支持全部 8 种 JsonType
 * @param ...  JSON_STRING: const char*；JSON_INT/JSON_BOOL: int；
 *             JSON_FLOAT: double；JSON_NULL: 无需参数；
 *             JSON_ARRAY: JsonValueArray*；JSON_OBJECT: JsonObject*
 * @return JSON_OK 成功；JSON_ERR_DUPLICATE_KEY 键已存在（保留先出现的值，本次不添加）；
 *         JSON_ERR_NULL_INPUT / JSON_ERR_MEMORY 等其他错误码表示失败
 */
JsonError json_add_pair(JsonObject* obj, const char* key, JsonType type, ...);/*... 表示函数可以接受任意数量的 JsonType 类型的参数*/

/**
 * @brief 判断对象中是否已存在某个键（用于重复键检测）。
 * @param obj 目标对象
 * @param key 键名
 * @return 存在返回 true
 */
bool json_key_exists(const JsonObject* obj, const char* key);

/**
 * @brief 按键名查找键值对。
 * @param obj 目标对象
 * @param key 键名
 * @return 命中的键值对（指向对象内部，不需要释放）；未找到返回 NULL
 */
JsonPair* json_find_by_key(JsonObject* obj, const char* key);

/**
 * @brief 按值的文本形式查找键值对。
 * @param obj        目标对象
 * @param value_text 值的文本（字符串取内容本身，数字/布尔取打印形式，
 *                   数组/对象取紧凑 JSON 文本）
 * @return 第一个命中的键值对（指向对象内部，不需要释放）；未找到返回 NULL
 */
JsonPair* json_find_by_value(JsonObject* obj, const char* value_text);

/* ============================ 数组操作 ============================ */

/**
 * @brief 创建一个空的 JSON 数组。
 * @return 新数组；内存不足时返回 NULL
 */
JsonValueArray* json_array_create(void);

/**
 * @brief 向数组追加一个元素（没有键，参数规则与 json_add_pair 相同）。
 * @param arr  目标数组
 * @param type 值类型
 * @param ...  按类型传入的值
 * @return JSON_OK 成功；其他错误码表示失败
 */
JsonError json_array_add(JsonValueArray* arr, JsonType type, ...);

/**
 * @brief 释放数组及其全部元素（含嵌套对象/数组）。
 * @param arr 目标数组，可为 NULL
 */
void json_array_free(JsonValueArray* arr);

/* ============================ 输出 ============================ */

/**
 * @brief 把对象序列化为 JSON 文本。
 * @param obj      目标对象
 * @param beautify true 输出美化格式（4 空格缩进），false 输出紧凑格式
 * @return 堆内存字符串（调用方用 free 释放）；失败返回 NULL
 */
char* json_dump(const JsonObject* obj, bool beautify);

/**
 * @brief 把单个值序列化为 JSON 文本（用于打印查询结果）。
 * @param pair     目标值
 * @param beautify 是否美化输出
 * @return 堆内存字符串（调用方用 free 释放）；失败返回 NULL
 */
char* json_value_dump(const JsonPair* pair, bool beautify);

/* ============================ 释放 ============================ */

/**
 * @brief 释放对象及其内部的全部分配（含嵌套对象/数组）。
 * @param obj 目标对象，可为 NULL
 */
void json_free(JsonObject* obj);

/**
 * @brief 释放单个值（键名 + 值，含嵌套结构）。
 * @param pair 目标值，可为 NULL
 */
void json_free_pair(JsonPair* pair);

/* ============================ 解析入口 ============================ */

/**
 * @brief 把 JSON 文本解析为 JsonObject（根节点必须是对象）。
 * @param json_str 待解析文本
 * @return 解析结果；失败返回 NULL。旧版本接口，等价于 json_change_ex(json_str, NULL)
 */
JsonObject* json_change(const char* json_str);

/**
 * @brief 把 JSON 文本解析为 JsonObject，并输出错误详情。
 * @param json_str 待解析文本
 * @param err      可为 NULL；非 NULL 时写入错误详情
 * @return 解析结果；失败返回 NULL。成功但存在重复键时返回非 NULL，同时 err->code 为
 *         JSON_ERR_DUPLICATE_KEY（警告，重复键被跳过，先出现的值保留）
 */
JsonObject* json_change_ex(const char* json_str, JsonErrorInfo* err);

#endif
