# Architecture

## Overview

一个仅使用 C 标准库实现的 JSON 学习项目，包含可复用的核心库与交互式命令行程序。 | A JSON learning project written in C with only the standard library. It contains a reusable core library and an interactive command-line program.

## Stack

- Primary: c (C11, standard library only)
- Detected: c (6)

## Directory Layout

```text
.github/
├── ISSUE_TEMPLATE/bug_report.yml
├── pull_request_template.md
└── workflows/ci.yml
docs/ARCHITECTURE.md
tests/
├── mem_hook.c
├── test_cli.c
└── test_json.c
.gitignore
AGENTS.md
CHANGELOG.md
CODE_OF_CONDUCT.md
CONTRIBUTING.md
json.c
json.h
LICENSE
main.c
Makefile
README.en.md
README.md
SECURITY.md
```

## Key Files

- `json.h` / `json.c`: core library (types, validation, parsing, building, printing, querying)
- `main.c`: interactive CLI and the only file performing terminal I/O
- `Makefile`: build and test entry points
- `tests/`: unit tests, CLI regression tests, and allocation-tracking memory checks

## Data Flow / Runtime

- **Build flow**: `main.c` menu input → `json_create` / `json_array_create` → `json_add_pair` / `json_array_add` (recursive for arrays and nested objects) → `json_dump` / `json_value_dump` (compact or beautified output) → `json_free` / `json_array_free`.
- **Parse/query flow**: `main.c` menu input → `json_validate` / `json_change_ex` → internal parser (`parse_value`, `parse_object`, `parse_array`, `parse_string`, `parse_number`) → `JsonObject` → `json_find_by_key` / `json_find_by_value` or `json_dump`.
- **Errors**: public APIs return `JsonError` and fill `JsonErrorInfo` with position and detail; duplicate keys keep the first parsed value.
- **Memory**: objects and arrays grow dynamically (`object_grow`, `array_grow`); output and input buffers use a growable `StrBuf`; all allocations are released through the unified free functions.

## Development Commands

- **Build:** `make`
- **Test:** `make test`
