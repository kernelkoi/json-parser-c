# ============================================================
#  JSON 组装与解析器 —— 一键构建与测试
#
#  常用命令（Windows + MinGW-w64 使用 mingw32-make，Linux/macOS 使用 make）：
#    mingw32-make            构建 main.exe（Linux/macOS 上为 main）
#    mingw32-make test       构建并运行全部测试（单元测试 + 命令行回归 + 内存检查）
#    mingw32-make test-unit  只跑核心库单元测试
#    mingw32-make test-cli   只跑命令行端到端回归测试
#    mingw32-make test-mem   只跑带内存分配统计的单元测试（检测泄漏）
#    mingw32-make clean      清理构建产物
# ============================================================

CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -g

TESTDIR   = tests

# 用链接器的 --wrap 把 malloc/free 等替换为测试钩子，统计分配与释放是否配对
WRAP_FLAGS = -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=free

# Windows 下产物带 .exe 后缀，且 cmd 执行当前目录程序时不需要 ./ 前缀；
# Linux/macOS 下无后缀，执行时必须加 ./（否则不会搜索当前目录）
ifeq ($(OS),Windows_NT)
EXE       = .exe
RUN       =
RM        = del /Q
SILENCE   = 2>nul
# del 不能处理正斜杠路径，故单独列出产物名
CLEAN_EXE = main.exe tests\test_json.exe tests\test_cli.exe tests\test_json_mem.exe
else
EXE       =
RUN       = ./
RM        = rm -f
SILENCE   =
CLEAN_EXE = main$(EXE) $(TESTDIR)/test_json$(EXE) $(TESTDIR)/test_cli$(EXE) $(TESTDIR)/test_json_mem$(EXE)
endif

TARGET    = main$(EXE)
TEST_UNIT = $(TESTDIR)/test_json$(EXE)
TEST_CLI  = $(TESTDIR)/test_cli$(EXE)
TEST_MEM  = $(TESTDIR)/test_json_mem$(EXE)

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
	$(RUN)$(TEST_UNIT)

test-cli: $(TARGET) $(TEST_CLI)
	$(RUN)$(TEST_CLI) $(RUN)$(TARGET)

test-mem: $(TEST_MEM)
	$(RUN)$(TEST_MEM)

clean:
	-$(RM) $(CLEAN_EXE) $(SILENCE)
	-$(RM) cli_script_*.txt $(SILENCE)
