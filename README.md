# JSON 组装与解析器

[![CI](https://github.com/kernelkoi/json-parser-c/actions/workflows/ci.yml/badge.svg)](https://github.com/kernelkoi/json-parser-c/actions/workflows/ci.yml)

一个仅使用 C 标准库实现的 JSON 学习项目，包含可复用的核心库与交互式命令行程序。 | A JSON learning project written in C with only the standard library. It contains a reusable core library and an interactive command-line program.

**简体中文** | [English](README.en.md)

- **核心库**（`json.h` / `json.c`）：纯 C 标准库实现，不含任何终端交互，错误通过错误码与错误详情返回，可被其他程序复用。
- **命令行程序**（`main.c`）：只负责菜单交互，把用户输入交给核心库并展示结果。

两条主流程：交互式组装 JSON 对象，以及校验、解析并查询 JSON 文本。

> 定位说明：本项目主要用于学习 JSON 文法、内存管理与测试方法。若需要生产级 JSON 库，
> 请使用 [yyjson](https://github.com/ibireme/yyjson)、[cJSON](https://github.com/DaveGamble/cJSON)
> 或 [jansson](https://github.com/akheron/jansson) 等成熟实现。

## 功能概览

- 通过菜单交互组装 JSON 对象。
- 组装菜单与核心库能力对齐，支持标准 JSON 类型：字符串、整数、浮点数、布尔值、`null`、数组与嵌套对象（数组与嵌套对象可以继续嵌套）。
- 使用动态数组保存键值对，容量不足时自动扩容。
- 对输入的 JSON 文本做完整校验，并返回错误枚举、出错位置与可读错误信息。
- 将 JSON 文本解析为内部 `JsonObject` 结构（支持数组、嵌套对象、`null` 与转义字符）。
- 以紧凑格式或美化格式打印 JSON（含嵌套缩进）。
- 按键或按值查询对象中的键值对。
- 检测重复键：解析时保留先出现的值，组装时给出提示且不覆盖已有值。
- 输入不再受固定长度限制（按键、字符串值、JSON 文本均为动态增长缓冲）。
- 统一释放对象及其动态分配的内存；提供单元测试、命令行回归测试与内存检查。

## 项目结构

```text
json-parser-c/
├── main.c            # 命令行入口、菜单和交互流程（唯一负责输入输出的文件）
├── json.h            # JSON 类型、数据结构、错误枚举和函数声明（含 Doxygen 注释）
├── json.c            # 核心库：组装、校验、解析、打印和查询实现
├── Makefile          # 一键构建与测试（Windows / Linux / macOS）
├── .github/
│   └── workflows/
│       └── ci.yml    # GitHub Actions：gcc 与 clang 下构建并运行全部测试
├── tests/
│   ├── test_json.c   # 核心库单元测试（正常/边界/错误输入）
│   ├── test_cli.c    # 命令行端到端回归测试（脚本化输入核对输出文案）
│   └── mem_hook.c    # 内存分配统计钩子，用于检测泄漏
├── README.md         # 中文说明（本文件，GitHub 默认显示）
├── README.en.md      # English README
└── LICENSE           # MIT 许可证
```

## 环境要求

- Windows、Linux 或其他支持 GCC 的环境
- GCC 编译器（Windows 可使用 MinGW-w64）
- GNU make（Windows 下 MinGW-w64 自带的是 `mingw32-make`）
- C 标准库，无第三方依赖

## 编译与运行

### GCC 命令行

在项目根目录执行：

```bash
gcc -std=c11 -Wall -Wextra -g json.c main.c -o main
```

运行程序：

```bash
./main
```

Windows 下可将输出文件名改为 `main.exe`：

```bash
gcc -std=c11 -Wall -Wextra -g json.c main.c -o main.exe
.\main.exe
```

### Makefile（推荐）

```bash
make            # 构建 main（Windows 下为 main.exe；Windows 请使用 mingw32-make）
make test       # 构建并运行全部测试
make test-unit  # 只跑核心库单元测试
make test-cli   # 只跑命令行端到端回归测试
make test-mem   # 只跑带内存检查的单元测试
make clean      # 清理构建产物
```

Makefile 使用 GCC 和 GNU make；Windows 下请将上面的 `make` 替换为
`mingw32-make`。构建产物会被 `.gitignore` 忽略，不需要提交到仓库。

### VS Code

项目已配置默认构建任务 **C/C++: gcc.exe 生成活动文件**。在 VS Code 中执行“运行生成任务”即可生成项目根目录下的 `main.exe`。

## 测试

`make test` 会依次完成三件事，全部通过时返回码为 0（GitHub Actions 在 gcc 与 clang 下各跑一遍）：

| 测试 | 覆盖内容 |
| --- | --- |
| `tests/test_json.c`（152 条断言） | 合法/非法 JSON 校验、嵌套对象、数组、`null`、转义字符与 Unicode、数字类型与范围、紧凑/美化输出格式、7 种类型的组装、按键/按值查询、重复键、10 万字符超长输入、超长键名、超长数字、深层嵌套、NULL 入参、反复解析稳定性 |
| `tests/test_cli.c`（57 条断言） | 用脚本化输入跑真实命令行程序，核对组装（含 `null`、数组、数组套数组、嵌套对象的递归录入）、打印（紧凑/美化）、查键/查值、解析成功与失败提示、重复键提示、超长输入与退出流程的输出文案 |
| `tests/test_json_mem` | 用链接器 `--wrap` 统计 `malloc/free`，验证所有路径（含错误路径）都能配对释放，无内存泄漏 |

## 使用说明

程序启动后显示主菜单：

```text
========== JSON 组装 & 解析器 ==========
1. JSON 组装
2. JSON 解析
0. 退出程序
```

### 1. JSON 组装

选择 `1` 后，按提示输入键和值：

1. 输入 `y` 开始添加键值对，输入 `n` 结束录入。
2. 输入键名。
3. 选择值类型：`1.字符串 2.整数 3.浮点数 4.布尔值 5.null 6.数组 7.嵌套对象`。
4. 输入对应的值。
   - 选择 `5. null` 时不读取任何输入，直接写入 `null`。
   - 选择 `6. 数组` 后会循环询问 `是否向数组添加元素[y/n]：`，每添加一个元素都会重新询问元素类型，
     元素同样可以是字符串、整数、浮点数、布尔值、`null`、数组或嵌套对象（可无限嵌套）。
   - 选择 `7. 嵌套对象` 后，会复用与顶层相同的录入流程（问键、问类型、读值），录入完成后挂到当前键上。
5. 录入结束后，可打印 JSON 或查询键值对。

示例结果：

```json
{"name": "Alice", "age": 20, "score": 92.5, "isStudent": true, "grade": "A"}
```

选择美化格式时，输出类似：

```json
{
    "name": "Alice",
    "age": 20,
    "score": 92.5,
    "isStudent": true,
    "grade": "A"
}
```

如果输入的键已经存在，程序会打印 `键 "xxx" 已存在，本次输入已忽略`，保留先添加的值。

组装含数组、`null` 与嵌套对象的对象时，按下面的顺序回答提示（`name`/`age` 与前面相同，这里以 `tags` 和 `info` 为例）：

```text
是否添加键值对[y/n]：y
请输入键:tags
请输入值的类型[1.字符串 2.整数 3.浮点数 4.布尔值 5.null 6.数组 7.嵌套对象]：6
是否向数组添加元素[y/n]：y
请输入值的类型[1.字符串 2.整数 3.浮点数 4.布尔值 5.null 6.数组 7.嵌套对象]：1
请输入字符串值：c
是否向数组添加元素[y/n]：y
请输入值的类型[1.字符串 2.整数 3.浮点数 4.布尔值 5.null 6.数组 7.嵌套对象]：5
是否向数组添加元素[y/n]：y
请输入值的类型[1.字符串 2.整数 3.浮点数 4.布尔值 5.null 6.数组 7.嵌套对象]：2
请输入整数值：20
是否向数组添加元素[y/n]：n
是否添加键值对[y/n]：y
请输入键:info
请输入值的类型[1.字符串 2.整数 3.浮点数 4.布尔值 5.null 6.数组 7.嵌套对象]：7
是否添加键值对[y/n]：y
请输入键:school
请输入值的类型[1.字符串 2.整数 3.浮点数 4.布尔值 5.null 6.数组 7.嵌套对象]：1
请输入字符串值：SWPU
是否添加键值对[y/n]：n
是否添加键值对[y/n]：n
```

选择美化格式后输出：

```json
{
    "name": "Alice",
    "age": 20,
    "tags": [
        "c",
        null,
        20
    ],
    "info": {
        "school": "SWPU"
    }
}
```

### 2. JSON 解析

选择 `2` 后：

1. 输入一段 JSON 文本。
2. 程序调用 `json_validate` 校验，失败时给出具体原因（空输入、长度不足、结构错误、数字/转义非法等）。
3. 校验通过后调用 `json_change` 转换为 `JsonObject`。
4. 在解析菜单中选择打印或查询。

示例输入（含数组、嵌套对象与 `null`）：

```json
{"name":"Alice","age":20,"tags":["c","json",null],"info":{"school":"SWPU"},"active":true}
```

解析后输出（紧凑格式）：

```json
{"name": "Alice", "age": 20, "tags": ["c", "json", null ], "info": {"school": "SWPU" }, "active": true }
```

解析后的操作菜单：

```text
请选择操作[0.退出 1.打印JSON 2.查询键值对]：
```

查询时可以选择：

- `0`：输入键名，查找对应值。
- `1`：输入值文本，查找对应键（字符串取内容本身，数字/布尔取打印形式，数组/对象取紧凑 JSON 文本）。

## 核心数据结构

### `JsonType`

```c
typedef enum {
    JSON_STRING,   /* 字符串 */
    JSON_INT,      /* 整数 */
    JSON_FLOAT,    /* 浮点数 */
    JSON_BOOL,     /* 布尔值 */
    JSON_NULL,     /* null 字面量 */
    JSON_ARRAY,    /* 数组 */
    JSON_OBJECT    /* 嵌套对象 */
} JsonType;
```

### `JsonPair`

表示一个键值对（数组元素也复用它，此时 `key` 为 `NULL`）。`key` 保存键名，`type` 表示值类型，`value` 使用联合体保存具体值；`obj` / `arr` 指向嵌套对象与数组，从而形成递归结构。

### `JsonObject` 与 `JsonValueArray`

```c
struct JsonObject {
    JsonPair* pairs;    /* 键值对动态数组 */
    int count;          /* 当前键值对数量 */
    int capacity;       /* 动态数组容量（自动扩容） */
};

struct JsonValueArray {
    JsonPair* items;    /* 元素动态数组（元素没有键） */
    int count;
    int capacity;
};
```

## 核心接口

| 接口 | 作用 |
| --- | --- |
| `json_create` | 创建空的 JSON 对象 |
| `json_array_create` | 创建空的 JSON 数组 |
| `json_add_pair` | 向对象添加键值对，使用可变参数传入值，返回错误码 |
| `json_array_add` | 向数组追加元素，返回错误码 |
| `json_key_exists` | 判断键是否已存在（重复键检测） |
| `json_find_by_key` | 按键名查找键值对 |
| `json_find_by_value` | 按值的文本形式查找键值对 |
| `json_dump` | 把对象序列化为 JSON 文本（紧凑/美化） |
| `json_value_dump` | 把单个值序列化为 JSON 文本 |
| `json_validate` | 校验 JSON 文本，返回错误枚举与错误详情 |
| `json_parse_value` | 解析任意 JSON 值（根节点可以是数组或标量） |
| `json_change` / `json_change_ex` | 把 JSON 文本解析为 `JsonObject`（根节点必须是对象） |
| `json_free` / `json_array_free` / `json_free_pair` | 统一释放内存，支持嵌套结构 |

### 接口变更对照（旧版本 → 新版本）

| 旧接口 | 新接口 | 说明 |
| --- | --- | --- |
| `int is_valid_json(const char*)` | `JsonError json_validate(const char*, JsonErrorInfo*)` | 魔法返回码 10/0/1/2/5 改为错误枚举，并带出错位置与可读信息 |
| `void json_add_pair(...)` | `JsonError json_add_pair(...)` | 返回错误码，可上报内存失败、NULL 入参、重复键 |
| `void json_print(JsonObject*)`<br>（内部先询问格式再 printf） | `char* json_dump(const JsonObject*, bool beautify)` | 打印不再与终端耦合：库返回字符串，CLI 负责提示与输出 |
| `JsonPair* json_find(JsonObject*, int)`<br>（内部 fgets/printf） | `JsonPair* json_find_by_key(...)`<br>`JsonPair* json_find_by_value(...)` | 拆分按键/按值查询，纯函数式，不带输入输出 |
| — | `json_change_ex(const char*, JsonErrorInfo*)` | 解析失败时给出具体原因 |

## 错误码

| 错误码 | 含义 |
| --- | --- |
| `JSON_OK` | 校验/解析成功 |
| `JSON_ERR_NULL_INPUT` | 入参指针为空 |
| `JSON_ERR_EMPTY` | 输入为空串或只有空白字符 |
| `JSON_ERR_TOO_SHORT` | 输入长度小于 2 个字符（保留旧版本语义） |
| `JSON_ERR_NOT_OBJECT` | 根节点不是 JSON 对象（`json_change` 要求对象） |
| `JSON_ERR_EXPECT_KEY` | 对象的键必须是字符串 |
| `JSON_ERR_EXPECT_COLON` | 键之后缺少冒号 |
| `JSON_ERR_EXPECT_VALUE` | 缺少值或值的类型非法 |
| `JSON_ERR_EXPECT_COMMA_OR_END` | 成员之后应为逗号或结束符号 |
| `JSON_ERR_UNEXPECTED_CHAR` | 出现无法识别的字符 |
| `JSON_ERR_UNTERMINATED_STRING` | 字符串缺少结束引号 |
| `JSON_ERR_INVALID_ESCAPE` | 非法转义序列（含 `\uXXXX` 与代理对错误） |
| `JSON_ERR_INVALID_CONTROL_CHAR` | 字符串中出现未转义的控制字符 |
| `JSON_ERR_INVALID_NUMBER` | 数字格式非法或超出可表示范围 |
| `JSON_ERR_INVALID_LITERAL` | 字面量不是 `true` / `false` / `null` |
| `JSON_ERR_TRAILING_GARBAGE` | JSON 值之后存在多余内容 |
| `JSON_ERR_DUPLICATE_KEY` | 存在重复键（非致命，保留先出现的值） |
| `JSON_ERR_TOO_DEEP` | 嵌套层级超过 `JSON_MAX_DEPTH`（128） |
| `JSON_ERR_MEMORY` | 内存分配失败 |

## 执行流程

```mermaid
flowchart TD
    A[启动 main] --> B{主菜单}
    B -->|1| C[json_Enc 组装]
    B -->|2| D[json_Ana 解析]
    B -->|0| E[退出]
    B -->|其他| B
    C --> C1[json_create]
    C1 --> C2[输入键值对 动态缓冲]
    C2 --> C3[json_add_pair 重复键提示]
    C3 --> C4[json_dump 打印 或 json_find 查询]
    C4 --> C5[json_free]
    C5 --> B
    D --> D1[读取 JSON 文本 动态缓冲]
    D1 --> D2[json_validate]
    D2 -->|通过| D3[json_change]
    D3 --> D4[打印或查询]
    D4 --> D5[json_free]
    D5 --> B
    D2 -->|失败 输出错误信息| D1
```

## 已知限制

当前实现适合学习和演示，主要限制包括：

- 数值使用 `int` 与 `float` 保存：整数超出 `int` 范围时退回浮点保存，浮点超出 `float` 范围时按错误拒绝，不适合作为高精度数据交换格式。
- `\u0000` 解码后是 NUL 字节，受 C 字符串语义限制会截断后续内容。
- 嵌套深度上限为 128 层，超过后返回 `JSON_ERR_TOO_DEEP`。
- 重复键只保留先出现的值，不做合并或报错终止。
- 美化格式与紧凑格式沿用了旧版本的排版风格（紧凑格式在结束符号前保留一个空格），未遵循 `jsonlint` 等工具的严格风格。

## 后续改进方向

- 支持任意精度数值（如 decNumber 或字符串保存大整数）。
- 输出时对非 ASCII 字符提供可选的 `\uXXXX` 转义模式。
- 增加按路径查询（如 `a.b[0]`）与键值对的修改、删除操作。
- 增加模糊测试（fuzzing）与更完整的边界用例。
- 提供 CMake 构建脚本。

## 许可证

本项目采用 [MIT License](./LICENSE)。