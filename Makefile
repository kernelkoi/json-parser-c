# ============================================================
#  JSON 组装与解析器 —— 一键构建与测试
#
#  常用命令（Windows + MinGW-w64 使用 mingw32-make，Linux/macOS 使用 make）：
#    mingw32-make            构建 main.exe
#    mingw32-make test       构建并运行全部测试（单元测试 + 命令行回归 + 内存检查）
#    mingw32-make test-unit  只跑核心库单元测试
#    mingw32-make test-cli   只跑命令行端到端回归测试
#    mingw32-make test-mem   只跑带内存分配统计的单元测试（检测泄漏）
#    mingw32-make clean      清理构建产物
# ============================================================

CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -g

TARGET    = main.exe
TESTDIR   = tests
TEST_UNIT = $(TESTDIR)/test_json.exe
TEST_CLI  = $(TESTDIR)/test_cli.exe
TEST_MEM  = $(TESTDIR)/test_json_mem.exe

# 用链接器的 --wrap 把 malloc/free 等替换为测试钩子，统计分配与释放是否配对
WRAP_FLAGS = -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free

# Windows 的 cmd 没有 rm，改用 del（del 不能处理正斜杠路径，故单独列出产物名）
ifeq ($(OS),Windows_NT)
RM        = del /Q
SILENCE   = 2>nul
CLEAN_EXE = main.exe tests\test_json.exe tests\test_cli.exe tests\test_json_mem.exe tests\probe_wrap.exe tests\probe_asan.exe tests\probe_leak.exe
else
RM        = rm -f
SILENCE   =
CLEAN_EXE = main.exe tests/test_json.exe tests/test_cli.exe tests/test_json_mem.exe tests/probe_wrap.exe tests/probe_asan.exe tests/probe_leak.exe
endif

.PHONY: all test test-unit test-cli test-mem clean

all: $(TARGET)

$(TARGET): json.c main.c json.h
	$(CC) $(CFLAGS) json.c main.c -o $(TARGET)

$(TEST_UNIT): $(TESTDIR)/test_json.c json.c json.h
	$(CC) $(CFLAGS) $(TESTDIR)/test_json.c json.c -o $(TEST_UNIT)

$(TEST_CLI): $(TESTDIR)/test_cli.c
	$(CC) $(CFLAGS) $(TESTDIR)/test_cli.c -o $(TEST_CLI)

$(TEST_MEM): $(TESTDIR)/test_json.c $(TESTDIR)/mem_hook.c json.c json.h
	$(CC) $(CFLAGS) -DJSON_TEST_WITH_MEM_HOOK $(TESTDIR)/test_json.c $(TESTDIR)/mem_hook.c json.c -o $(TEST_MEM) $(WRAP_FLAGS)

test: test-unit test-cli test-mem

test-unit: $(TEST_UNIT)
	$(TEST_UNIT)

test-cli: $(TARGET) $(TEST_CLI)
	$(TEST_CLI) $(TARGET)

test-mem: $(TEST_MEM)
	$(TEST_MEM)

clean:
	-$(RM) $(CLEAN_EXE) $(SILENCE)
	-$(RM) cli_script_*.txt $(SILENCE)
