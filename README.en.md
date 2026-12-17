# JSON Builder & Parser (C)

[![CI](https://github.com/kernelkoi/json-parser-c/actions/workflows/ci.yml/badge.svg)](https://github.com/kernelkoi/json-parser-c/actions/workflows/ci.yml)

一个仅使用 C 标准库实现的 JSON 学习项目，包含可复用的核心库与交互式命令行程序。 | A JSON learning project written in C with only the standard library. It contains a reusable core library and an interactive command-line program.

[简体中文](README.md) | **English**

- **Core library** (`json.h` / `json.c`): plain C standard library, no terminal I/O. Errors are
  reported through error codes and structured error details, so the library can be reused by
  other programs.
- **CLI** (`main.c`): only handles menu interaction, passing user input to the core library
  and displaying results.

Two main flows: interactively building JSON objects, and validating, parsing and querying
JSON text.

> Scope: this project is mainly a study of the JSON grammar, memory management and testing
> techniques. For production use, pick a mature library such as
> [yyjson](https://github.com/ibireme/yyjson), [cJSON](https://github.com/DaveGamble/cJSON)
> or [jansson](https://github.com/akheron/jansson).

## Features

- Build JSON objects interactively through menus.
- The builder supports every standard JSON type: string, integer, float, boolean, `null`,
  array and nested object (arrays and objects can nest arbitrarily).
- Key-value pairs are stored in a dynamic array that grows automatically.
- Full validation of input JSON text with an error enum, error position and a readable message.
- Parse JSON text into the internal `JsonObject` structure (arrays, nested objects, `null`
  and escape sequences included).
- Print JSON in compact or pretty form (with nested indentation).
- Look up pairs by key or by value.
- Duplicate-key detection: when parsing, the first value wins; when building, the user is
  warned and the existing value is kept.
- No fixed input length limits (keys, string values and JSON text all use growable buffers).
- Unified release of an object and all of its allocations; unit tests, CLI regression tests
  and a memory-leak check are included.

## Project layout

```text
json-parser-c/
├── main.c            # CLI entry, menus and interaction (the only file doing I/O)
├── json.h            # JSON types, data structures, error enum, declarations (Doxygen)
├── json.c            # Core library: build, validate, parse, print, query
├── Makefile          # One-command build and tests (Windows / Linux / macOS)
├── .github/
│   └── workflows/
│       └── ci.yml    # GitHub Actions: build and run all tests with gcc and clang
├── tests/
│   ├── test_json.c   # Core library unit tests (valid/invalid/boundary input)
│   ├── test_cli.c    # End-to-end CLI regression tests (scripted input vs. output text)
│   └── mem_hook.c    # Allocation-tracking hook used to detect leaks
├── README.md         # Chinese documentation (default display)
├── README.en.md      # English README (this file)
└── LICENSE           # MIT license
```

## Requirements

- Windows, Linux or any environment with GCC
- A C compiler (MinGW-w64 on Windows)
- GNU make (`mingw32-make` ships with MinGW-w64 on Windows)
- C standard library only, no third-party dependencies

## Building and running

### Plain GCC

From the project root:

```bash
gcc -std=c11 -Wall -Wextra -g json.c main.c -o main
```

Run it:

```bash
./main
```

On Windows, name the output `main.exe`:

```bash
gcc -std=c11 -Wall -Wextra -g json.c main.c -o main.exe
.\main.exe
```

### Makefile (recommended)

```bash
make            # build main (main.exe on Windows; use mingw32-make there)
make test       # build and run all tests
make test-unit  # unit tests only
make test-cli   # end-to-end CLI regression tests only
make test-mem   # unit tests with allocation tracking
make clean      # remove build artifacts
```

The Makefile uses GCC and GNU make; on Windows replace `make` with `mingw32-make`.
Build artifacts are ignored by `.gitignore` and should not be committed.

### VS Code

The default build task **C/C++: gcc.exe build active file** is preconfigured. Run
"Run Build Task" in VS Code to produce `main.exe` in the project root.

## Tests

`make test` runs three suites and exits with 0 only if all of them pass. GitHub Actions
runs the same suite with both gcc and clang on Ubuntu.

| Suite | Coverage |
| --- | --- |
| `tests/test_json.c` (152 assertions) | Valid/invalid validation, nested objects, arrays, `null`, escapes and Unicode, numeric types and ranges, compact/pretty output, all seven value types, key/value lookup, duplicate keys, 100k-character input, very long keys, very long numbers, deep nesting, NULL arguments, repeated parse/free stability |
| `tests/test_cli.c` (57 assertions) | Runs the real CLI with scripted input and checks the output text: building (including `null`, arrays, nested arrays and recursive nested objects), printing (compact/pretty), key/value lookup, parse success/failure messages, duplicate-key warning, oversized input and exit flow |
| `tests/test_json_mem` | Counts `malloc`/`free` through the linker's `--wrap` to verify every path (including error paths) frees what it allocates: no leaks |

Example session for the builder menu:

```text
========== JSON Builder & Parser ==========
1. Build JSON
2. Parse JSON
0. Exit
```

## Usage

### 1. Building JSON

Choose `1`, then follow the prompts:

1. Enter `y` to add a pair, `n` to finish.
2. Enter the key.
3. Choose the value type: `1.string 2.integer 3.float 4.boolean 5.null 6.array 7.nested object`.
4. Enter the value.
   - `5. null` reads nothing and writes `null` directly.
   - `6. array` repeatedly asks `Add an element to the array[y/n]:`. Each element re-asks
     for its type and may itself be a string, integer, float, boolean, `null`, array or
     nested object (arbitrarily nested).
   - `7. nested object` reuses the top-level entry flow (key, type, value) and attaches the
     resulting object to the current key.
5. After entry finishes, print the JSON or query pairs.

Example result:

```json
{"name": "Alice", "age": 20, "score": 92.5, "isStudent": true, "grade": "A"}
```

Pretty output looks like:

```json
{
    "name": "Alice",
    "age": 20,
    "score": 92.5,
    "isStudent": true,
    "grade": "A"
}
```

If a key already exists, the program prints `key "xxx" already exists; input ignored` and keeps
the earlier value.

Building an object with arrays, `null` and nested objects (keys `tags` and `info` added to the
example above) looks like this:

```text
Add a pair[y/n]: y
Key: tags
Value type [1.string 2.integer 3.float 4.boolean 5.null 6.array 7.nested object]: 6
Add an element to the array[y/n]: y
Value type [1.string 2.integer 3.float 4.boolean 5.null 6.array 7.nested object]: 1
String value: c
Add an element to the array[y/n]: y
Value type [1.string 2.integer 3.float 4.boolean 5.null 6.array 7.nested object]: 5
Add an element to the array[y/n]: y
Value type [1.string 2.integer 3.float 4.boolean 5.null 6.array 7.nested object]: 2
Integer value: 20
Add an element to the array[y/n]: n
Add a pair[y/n]: y
Key: info
Value type [1.string 2.integer 3.float 4.boolean 5.null 6.array 7.nested object]: 7
Add a pair[y/n]: y
Key: school
Value type [1.string 2.integer 3.float 4.boolean 5.null 6.array 7.nested object]: 1
String value: SWPU
Add a pair[y/n]: n
Add a pair[y/n]: n
```

Pretty output:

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

### 2. Parsing JSON

Choose `2`, then:

1. Enter a JSON document.
2. `json_validate` validates it and reports the exact cause on failure (empty input, too short,
   structural errors, invalid numbers/escapes, ...).
3. On success, `json_change` converts it to a `JsonObject`.
4. The parse menu offers printing or querying.

Example input (arrays, nested objects and `null`):

```json
{"name":"Alice","age":20,"tags":["c","json",null],"info":{"school":"SWPU"},"active":true}
```

Compact output after parsing:

```json
{"name": "Alice", "age": 20, "tags": ["c", "json", null ], "info": {"school": "SWPU" }, "active": true }
```

The parse menu:

```text
Choose an action [0.exit 1.print JSON 2.query pairs]:
```

Queries:

- `0`: enter a key, find its value.
- `1`: enter value text, find the matching key (strings by content, numbers/booleans by their
  printed form, arrays/objects by their compact JSON text).

## Core data structures

### `JsonType`

```c
typedef enum {
    JSON_STRING,   /* string */
    JSON_INT,      /* integer */
    JSON_FLOAT,    /* float */
    JSON_BOOL,     /* boolean */
    JSON_NULL,     /* null literal */
    JSON_ARRAY,    /* array */
    JSON_OBJECT    /* nested object */
} JsonType;
```

### `JsonPair`

Represents one key-value pair (array elements reuse it with `key == NULL`). `key` holds the
key name, `type` the value type and `value` a union with the concrete value. `obj` / `arr`
point to nested objects/arrays, forming the recursive structure.

### `JsonObject` and `JsonValueArray`

```c
struct JsonObject {
    JsonPair* pairs;    /* dynamic array of pairs */
    int count;          /* current pair count */
    int capacity;       /* capacity (grows automatically) */
};

struct JsonValueArray {
    JsonPair* items;    /* dynamic array of elements (no keys) */
    int count;
    int capacity;
};
```

## API

| Function | Purpose |
| --- | --- |
| `json_create` | Create an empty JSON object |
| `json_array_create` | Create an empty JSON array |
| `json_add_pair` | Add a key-value pair (variadic values), returns an error code |
| `json_array_add` | Append an array element, returns an error code |
| `json_key_exists` | Check whether a key exists (duplicate-key detection) |
| `json_find_by_key` | Look up a pair by key |
| `json_find_by_value` | Look up a pair by value text |
| `json_dump` | Serialize an object to text (compact/pretty) |
| `json_value_dump` | Serialize a single value to text |
| `json_validate` | Validate JSON text, returning an error enum and details |
| `json_parse_value` | Parse any JSON value (root may be an array or scalar) |
| `json_change` / `json_change_ex` | Parse JSON text into a `JsonObject` (root must be an object) |
| `json_free` / `json_array_free` / `json_free_pair` | Release memory, including nested structures |

### API migration (old → new)

| Old API | New API | Notes |
| --- | --- | --- |
| `int is_valid_json(const char*)` | `JsonError json_validate(const char*, JsonErrorInfo*)` | Magic return codes 10/0/1/2/5 replaced by an error enum plus position and message |
| `void json_add_pair(...)` | `JsonError json_add_pair(...)` | Returns errors for allocation failure, NULL arguments and duplicate keys |
| `void json_print(JsonObject*)`<br>(asked for format and printed internally) | `char* json_dump(const JsonObject*, bool beautify)` | Printing is no longer coupled to the terminal: the library returns a string, the CLI displays it |
| `JsonPair* json_find(JsonObject*, int)`<br>(did fgets/printf internally) | `JsonPair* json_find_by_key(...)`<br>`JsonPair* json_find_by_value(...)` | Split into key/value lookups, pure functions, no I/O |
| — | `json_change_ex(const char*, JsonErrorInfo*)` | Reports the exact parse failure |

## Error codes

| Error | Meaning |
| --- | --- |
| `JSON_OK` | Validation/parsing succeeded |
| `JSON_ERR_NULL_INPUT` | NULL argument |
| `JSON_ERR_EMPTY` | Empty input or whitespace only |
| `JSON_ERR_TOO_SHORT` | Input shorter than 2 characters (legacy semantics) |
| `JSON_ERR_NOT_OBJECT` | Root is not a JSON object (`json_change` requires an object) |
| `JSON_ERR_EXPECT_KEY` | Object key is not a string |
| `JSON_ERR_EXPECT_COLON` | Missing colon after a key |
| `JSON_ERR_EXPECT_VALUE` | Missing value or invalid value type |
| `JSON_ERR_EXPECT_COMMA_OR_END` | Expected a comma or the closing delimiter after a member |
| `JSON_ERR_UNEXPECTED_CHAR` | Unrecognized character |
| `JSON_ERR_UNTERMINATED_STRING` | String is missing its closing quote |
| `JSON_ERR_INVALID_ESCAPE` | Invalid escape sequence (including `\uXXXX` and surrogate errors) |
| `JSON_ERR_INVALID_CONTROL_CHAR` | Unescaped control character inside a string |
| `JSON_ERR_INVALID_NUMBER` | Malformed number or out-of-range value |
| `JSON_ERR_INVALID_LITERAL` | Literal is not `true` / `false` / `null` |
| `JSON_ERR_TRAILING_GARBAGE` | Extra content after the JSON value |
| `JSON_ERR_DUPLICATE_KEY` | Duplicate key (non-fatal; the first value is kept) |
| `JSON_ERR_TOO_DEEP` | Nesting deeper than `JSON_MAX_DEPTH` (128) |
| `JSON_ERR_MEMORY` | Allocation failure |

## Control flow

```mermaid
flowchart TD
    A[Start main] --> B{Main menu}
    B -->|1| C[json_Enc builder]
    B -->|2| D[json_Ana parser]
    B -->|0| E[Exit]
    B -->|other| B
    C --> C1[json_create]
    C1 --> C2[Read pairs, growable buffers]
    C2 --> C3[json_add_pair, duplicate-key warning]
    C3 --> C4[json_dump print or json_find query]
    C4 --> C5[json_free]
    C5 --> B
    D --> D1[Read JSON text, growable buffer]
    D1 --> D2[json_validate]
    D2 -->|ok| D3[json_change]
    D3 --> D4[Print or query]
    D4 --> D5[json_free]
    D5 --> B
    D2 -->|failure, print error| D1
```

## Known limitations

This implementation is intended for learning and demonstration:

- Numbers are stored as `int` and `float`. Integers outside `int` fall back to float;
  floats outside `float` range are rejected. Not suitable for high-precision data exchange.
- `\u0000` decodes to a NUL byte and, due to C string semantics, truncates the rest.
- Maximum nesting depth is 128; deeper input returns `JSON_ERR_TOO_DEEP`.
- Duplicate keys keep the first value; they are neither merged nor treated as fatal.
- Compact/pretty layout follows the legacy style (compact output keeps a space before the
  closing delimiter) rather than strict `jsonlint`-style formatting.

## Roadmap

- Arbitrary-precision numbers (decNumber or big integers stored as strings).
- Optional `\uXXXX` escaping for non-ASCII output.
- Path-based queries (e.g. `a.b[0]`) and pair update/delete operations.
- Fuzzing and a broader boundary-case corpus.
- A CMake build script.

## License

[MIT License](./LICENSE).