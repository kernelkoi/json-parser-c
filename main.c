#include "json.h"

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <ctype.h>   
#include <stdlib.h>  

/* 输入流是否已结束（管道/重定向提前结束）：置位后各交互循环安全退出，避免死循环 */
static bool g_input_eof = false;

/*
 * 动态读取一行输入（P1-2：不再受固定缓冲区长度限制）。
 * 返回堆内存字符串，调用方负责 free；输入流结束且没有读到数据时返回 NULL。
 */
static char* read_line(void) {
    size_t cap = 128;
    size_t len = 0;
    char* buf = (char*)malloc(cap);
    if (!buf) return NULL;

    int c = EOF;
    while ((c = fgetc(stdin)) != EOF) {
        if (c == '\n') break;

        if (len + 1 >= cap) {
            size_t new_cap = cap * 2;
            char* grown = (char*)realloc(buf, new_cap);
            if (!grown) {
                free(buf);
                return NULL;
            }
            buf = grown;
            cap = new_cap;
        }
        buf[len++] = (char)c;
    }

    if (c == EOF) {
        g_input_eof = true;
        if (len == 0) {
            free(buf);
            return NULL;
        }
    }

    while (len > 0 && buf[len - 1] == '\r') len--;  /* 兼容 CRLF 行尾 */
    buf[len] = '\0';
    return buf;
}

int ask_menu_choice(const char* prompt) {
    printf("%s", prompt);

    char* buf = read_line();
    if (!buf) return -1;

    if (strlen(buf) == 0) {
        free(buf);
        return -1;
    }

    for (int i = 0; buf[i]; i++) {
        if (!isdigit((unsigned char)buf[i])) {
            free(buf);
            return -1;
        }
    }

    int value = atoi(buf);
    free(buf);
    return value;
}

/*
 * 询问 y/n：返回 1 表示 y，0 表示 n，-1 表示输入流结束。
 * 组装菜单里的“是否添加键值对”和“是否向数组添加元素”共用这里的校验逻辑。
 */
static int ask_yes_no(const char* prompt) {
    while (true) {
        printf("%s", prompt);

        char* buf = read_line();
        if (!buf) {
            if (g_input_eof) return -1;     /* 输入结束：交给上层收尾 */
            puts("输入失败");
            continue;
        }
        
        if (strlen(buf) != 1 || (buf[0] != 'y' && buf[0] != 'n')) {
            puts("输入无效，请输入 'y' 或 'n'");
            free(buf);
            continue;
        }
        
        int answer = (buf[0] == 'y') ? 1 : 0;
        free(buf);
        return answer;
    }
}

int put_key(){
    /* 语义与旧版本一致：1 表示继续录入，0 表示结束录入 */
    return ask_yes_no("是否添加键值对[y/n]：") == 1 ? 1 : 0;
}

/* 按查询方式输出结果（0 查键、1 查值），输出文案与旧版本完全一致 */
static void find_and_report(JsonObject* obj, int key_value) {
    if (key_value == 0) {
        printf("请输入要查询的键：");

        char* key = read_line();
        if (!key) return;

        JsonPair* pair = json_find_by_key(obj, key);
        if (pair) {
            char* text = json_value_dump(pair, false);
            printf("找到键 %s ，值为 %s\n", key, text ? text : "");
            free(text);
        } else {
            printf("未找到键 %s\n", key);
        }

        free(key);
    } else if (key_value == 1) {
        printf("请输入要查询的值：");

        char* value = read_line();
        if (!value) return;

        JsonPair* pair = json_find_by_value(obj, value);
        if (pair) {
            printf("找到值 %s ，键为 %s\n", value, pair->key);
        } else {
            printf("未找到值 %s\n", value);
        }

        free(value);
    }
}

/* 打印对象的操作菜单与旧版本一致：先询问格式，再输出 */
static void print_and_report(JsonObject* obj) {
    int choice = ask_menu_choice("请选择打印格式[0.紧凑格式 1.美化格式]：");
    if (g_input_eof) return;
    if (choice != 0 && choice != 1) return; 

    char* text = json_dump(obj, choice != 0);
    if (text) {
        printf("%s\n", text);
        free(text);
    }
}

/* ==================== 组装：递归录入 ==================== */

/* 目标容器：对象（带键）或数组（无键）二选一，两类录入共用同一套取值逻辑 */
typedef struct {
    JsonObject*     obj;    /* 非 NULL 表示写入对象成员 */
    JsonValueArray* arr;    /* 非 NULL 表示写入数组元素 */
    const char*     key;    /* 对象成员的键名，数组元素为 NULL */
} ValueTarget;

/* 当前组装嵌套深度：与核心库的 JSON_MAX_DEPTH 保持一致，避免非法输入耗尽栈 */
static int g_nest_depth = 0;

/* 把读好的值写入目标容器；参数按 JsonType 传入（约定与 json_add_pair 相同） */
static JsonError target_store(ValueTarget target, JsonType type, ...) {
    va_list args;
    va_start(args, type);

    JsonError err = JSON_OK;

    switch (type) {
        case JSON_STRING: {
            const char* text = va_arg(args, const char*);
            err = target.obj ? json_add_pair(target.obj, target.key, type, text)
                             : json_array_add(target.arr, type, text);
            break;
        }
        case JSON_INT: {
            int value = va_arg(args, int);
            err = target.obj ? json_add_pair(target.obj, target.key, type, value)
                             : json_array_add(target.arr, type, value);
            break;
        }
        case JSON_FLOAT: {
            double value = va_arg(args, double);
            err = target.obj ? json_add_pair(target.obj, target.key, type, value)
                             : json_array_add(target.arr, type, value);
            break;
        }
        case JSON_BOOL: {
            int value = va_arg(args, int);
            err = target.obj ? json_add_pair(target.obj, target.key, type, value)
                             : json_array_add(target.arr, type, value);
            break;
        }
        case JSON_NULL: {
            err = target.obj ? json_add_pair(target.obj, target.key, type)
                             : json_array_add(target.arr, type);
            break;
        }
        case JSON_ARRAY: {
            JsonValueArray* value = va_arg(args, JsonValueArray*);
            err = target.obj ? json_add_pair(target.obj, target.key, type, value)
                             : json_array_add(target.arr, type, value);
            break;
        }
        case JSON_OBJECT: {
            JsonObject* value = va_arg(args, JsonObject*);
            err = target.obj ? json_add_pair(target.obj, target.key, type, value)
                             : json_array_add(target.arr, type, value);
            break;
        }
        default:
            err = JSON_ERR_UNEXPECTED_CHAR;
            break;
    }

    va_end(args);
    return err;
}

/* 询问值类型：1.字符串 2.整数 3.浮点数 4.布尔值 5.null 6.数组 7.嵌套对象 */
static int read_value_type(void) {
    while (true) {
        int choice = ask_menu_choice("请输入值的类型[1.字符串 2.整数 3.浮点数 4.布尔值 5.null 6.数组 7.嵌套对象]：");
        if (g_input_eof) return -1;
        if (choice >= 1 && choice <= 7) return choice;
        puts("类型输入无效，请重新输入");
    }
}

/* 数组与嵌套对象互相递归，先做前向声明 */
static bool fill_object(JsonObject* obj);
static bool fill_array(JsonValueArray* arr);

/*
 * 按已选类型读入一个值并写入目标容器。
 * 返回 false 表示录入被中断（输入结束或创建失败），调用方负责释放半成品。
 */
static bool read_value_into(ValueTarget target, int type_choice, JsonError* err) {
    *err = JSON_OK;

    switch (type_choice) {
        case 1: {   /* 字符串 */
            printf("请输入字符串值：");
            char* text = read_line();
            if (!text) {
                if (!g_input_eof) puts("输入字符串失败，请重新输入");
                return false;
            }

            *err = target_store(target, JSON_STRING, text);
            free(text);
            return true;
        }
        case 2: {   /* 整数 */
            int value = 0;
            while (true) {
                value = ask_menu_choice("请输入整数值：");
                if (g_input_eof) return false;
                if (value != -1) break;
                puts("整数输入无效，请重新输入");
            }

            *err = target_store(target, JSON_INT, value);
            return true;
        }
        case 3: {   /* 浮点数 */
            double value = 0;
            bool valid = false;

            while (!valid) {
                printf("请输入浮点数值：");
                char* buf = read_line();
                if (!buf) {
                    if (g_input_eof) return false;
                    puts("输入失败");
                    continue;
                }

                char* endptr;
                value = strtod(buf, &endptr);//将字符串转换为浮点数，endptr指向第一个未转换的字符

                if (*endptr == '\0' && (value != 0 || strcmp(buf, "0") == 0 || strcmp(buf, "0.") == 0 || strcmp(buf, ".0") == 0)) {
                    valid = true;//前：转出来不是0，说明是合法的非零浮点数，后：判断是否为0.0或0.00等特殊情况
                } else {
                    puts("浮点数输入无效，请重新输入");
                }

                free(buf);
            }

            *err = target_store(target, JSON_FLOAT, value);
            return true;
        }
        case 4: {   /* 布尔值 */
            bool value = false;
            bool valid = false;

            while (!valid) {
                printf("请输入布尔值[true/false]：");
                char* buf = read_line();
                if (!buf) {
                    if (g_input_eof) return false;
                    puts("输入失败");
                    continue;
                }

                if (strcmp(buf, "true") == 0) {
                    value = true;
                    valid = true;
                } else if (strcmp(buf, "false") == 0) {
                    value = false;
                    valid = true;
                } else {
                    puts("布尔值只能是[true/false]，请重新输入");
                }

                free(buf);
            }

            *err = target_store(target, JSON_BOOL, value ? 1 : 0);
            return true;
        }
        case 5:     /* null：不读取任何输入 */
            *err = target_store(target, JSON_NULL);
            return true;
        case 6: {   /* 数组：递归录入元素 */
            if (g_nest_depth >= JSON_MAX_DEPTH) {
                puts("嵌套层级过深，已停止录入");
                return false;
            }

            JsonValueArray* arr = json_array_create();
            if (!arr) {
                puts("数组创建失败！");
                return false;
            }

            g_nest_depth++;
            bool filled = fill_array(arr);
            g_nest_depth--;

            if (!filled) {
                json_array_free(arr);
                return false;
            }

            *err = target_store(target, JSON_ARRAY, arr);
            if (*err != JSON_OK) {
                json_array_free(arr);   /* 添加失败时由本函数释放，避免泄漏 */
            }
            return true;
        }
        case 7: {   /* 嵌套对象：复用顶层对象的录入流程 */
            if (g_nest_depth >= JSON_MAX_DEPTH) {
                puts("嵌套层级过深，已停止录入");
                return false;
            }

            JsonObject* sub = json_create();
            if (!sub) {
                puts("JSON 对象创建失败！");
                return false;
            }

            g_nest_depth++;
            bool filled = fill_object(sub);
            g_nest_depth--;

            if (!filled) {
                json_free(sub);
                return false;
            }

            *err = target_store(target, JSON_OBJECT, sub);
            if (*err != JSON_OK) {
                json_free(sub);
            }
            return true;
        }
        default:
            *err = JSON_ERR_UNEXPECTED_CHAR;
            return true;
    }
}

/* 录入一个数组元素：问类型、读值、追加到数组（数组与嵌套对象可继续嵌套） */
static bool read_array_element(JsonValueArray* arr) {
    int type_choice = read_value_type();
    if (type_choice < 0) return false;

    ValueTarget target;
    target.obj = NULL;
    target.arr = arr;
    target.key = NULL;

    JsonError err = JSON_OK;
    if (!read_value_into(target, type_choice, &err)) return false;

    if (err != JSON_OK) {
        printf("数组元素添加失败：%s\n", json_strerror(err));
        return false;
    }

    return true;
}

/* 循环向数组添加元素，直到用户回答 n；返回 false 表示输入被中断 */
static bool fill_array(JsonValueArray* arr) {
    while (true) {
        int again = ask_yes_no("是否向数组添加元素[y/n]：");
        if (again != 1) return again == 0;

        if (!read_array_element(arr)) return false;
    }
}

/* 循环录入对象的键值对，直到用户回答 n；返回 false 表示输入被中断 */
static bool fill_object(JsonObject* obj) {
    while (true) {
        if (put_key() == 0) {
            return !g_input_eof;    /* 输入流结束按“中断”处理，避免上层继续使用半成品 */
        }

        printf("请输入键:");
        char* key = read_line();
        if (!key){
            puts("输入键失败");
            return false;
        }

        int type_choice = read_value_type();
        if (type_choice < 0) {
            free(key);
            return false;
        }

        ValueTarget target;
        target.obj = obj;
        target.arr = NULL;
        target.key = key;

        JsonError err = JSON_OK;
        bool ok = read_value_into(target, type_choice, &err);

        if (!ok) {
            free(key);
            return false;
        }

        /* 重复键检测（P1-3）：键已存在时保留先出现的值，本次输入忽略 */
        if (err == JSON_ERR_DUPLICATE_KEY) {
            printf("键 \"%s\" 已存在，本次输入已忽略\n", key);
        } else if (err != JSON_OK) {
            printf("键 \"%s\" 添加失败：%s\n", key, json_strerror(err));
        }

        free(key);
    }
}

void json_Enc(void)  {
    puts("========== JSON 组装 ==========");
    JsonObject* obj = json_create();
    if (obj == NULL) {
        puts("JSON 对象创建失败！");
        return;
    }

    g_nest_depth = 0;

    if (!fill_object(obj)) {
        json_free(obj);     /* 录入被中断：直接结束组装 */
        return;
    }

    if (obj->count > 0) {
        puts("\n JSON组装完成：");
        while (1) {
            int choice = ask_menu_choice("请选择操作[0.退出 1.打印JSON 2.查询键值对]：");
            if (g_input_eof) break;
            if(choice == -1){
                puts("输入无效，请重新输入。");
                continue;
            }
            if(choice == 0){
                puts("退出 JSON 组装功能");
                break;
            }
            if(choice == 1){
                print_and_report(obj);
                continue;
            }
            if(choice == 2){
                int key_value = ask_menu_choice("查键还是查值[0.查键 1.查值]：");
                if (g_input_eof) break;
                find_and_report(obj, key_value);
                continue;
            }
        }
    } else {
        puts("未添加任何键值对");
    }

    json_free(obj);
}

void json_Ana(void){
    puts("========== JSON 解析 ==========");
    
    while (1) {
        puts("是否输入 JSON 字符串[y/n]：");

        char* buf = read_line();
        if (!buf) {
            if (g_input_eof) break;
            puts("输入失败，请重新输入");
            continue;
        }
        
        if (strlen(buf) != 1 || (buf[0] != 'y' && buf[0] != 'n')) {
            puts("输入无效，请输入 'y' 或 'n'");
            free(buf);
            continue;
        }
        
        if (buf[0] == 'n') {
            puts("退出 JSON 解析功能");
            free(buf);
            break;
        }
        free(buf);

        printf("请输入 JSON 字符串：");
        char* json_str = read_line();
        if (!json_str) {
            if (g_input_eof) break;
            puts("输入失败，请重新输入");
            continue;
        }

        /* 第一步：校验（错误码 + 可读错误信息，替代旧版本魔法返回码） */
        JsonErrorInfo info;
        JsonError result = json_validate(json_str, &info);

        if (result != JSON_OK && result != JSON_ERR_DUPLICATE_KEY) {
            switch (info.code) {
                case JSON_ERR_EMPTY:      puts("输入为空，请重新输入");break;
                case JSON_ERR_TOO_SHORT:  puts("输入的 JSON 字符串长度小于 2 个字符，请重新输入");break;
                case JSON_ERR_NOT_OBJECT: puts("输入的 JSON 字符串不是以 '{' 开头或者不是以 '}' 结尾，请重新输入");break;
                default:                  puts("输入的 JSON 字符串格式错误，请重新输入");break;
            }
            free(json_str);
            continue;
        }

        /* 第二步：解析为对象（解析器同样支持数组、嵌套对象与 null） */
        JsonErrorInfo parse_info;
        JsonObject* obj = json_change_ex(json_str, &parse_info);
        free(json_str);

        if (!obj) {
            if (parse_info.code == JSON_ERR_NOT_OBJECT) {
                puts("输入的 JSON 字符串不是以 '{' 开头或者不是以 '}' 结尾，请重新输入");
            } else {
                puts("解析失败，请检查 JSON 格式");
            }
            continue;
        }

        if (result == JSON_ERR_DUPLICATE_KEY) {
            puts("输入的 JSON 字符串存在重复键，已保留先出现的值");
        }

        puts("输入json格式正确，解析成功");

        bool quit = false;
        while (1) {
            int choice = ask_menu_choice("请选择操作[0.退出 1.打印JSON 2.查询键值对]：");
            if (g_input_eof) break;
            if(choice == -1){
                puts("输入无效，请重新输入。");
                continue;
            }
            if(choice == 0){
                puts("退出 JSON 解析功能");
                quit = true;
                break;
            }
            if(choice == 1){
                print_and_report(obj);
                continue;
            }
            if(choice == 2){
                int key_value = ask_menu_choice("查键还是查值[0.查键 1.查值]：");
                if (g_input_eof) break;
                find_and_report(obj, key_value);
                continue;
            }
        }

        json_free(obj);     /* 旧版本在这里漏掉了释放，解析结果会泄漏 */

        if (quit) return;
    }
}  

int main(void) {
    while (true) {
        puts("\n========== JSON 组装 & 解析器 ==========");
        puts("1. JSON 组装");
        puts("2. JSON 解析");
        puts("0. 退出程序");

        int choice = ask_menu_choice("请输入功能编号: ");

        /* 输入流结束（管道/重定向）：直接退出，避免旧版本在 EOF 时死循环 */
        if (g_input_eof) break;

        if (choice == 0) {
            puts("程序已退出。");
            break;
        }
        if(choice == -1){
            puts("输入无效，请重新输入。");
            continue;
        } 

        switch (choice) {
            case 1:
                json_Enc();
                break;
            case 2:
                json_Ana();
                break;
            default:
                puts("无效选项，请重新输入。");
                break;
        }
    }
    return 0;
}
