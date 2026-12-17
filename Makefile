CC      := gcc
CFLAGS  := -std=c11 -Wall -Wextra -Werror -Wpedantic -O2 -Iinclude

CORE_SRC := core/engine.c core/hash.c core/sort.c core/search.c core/allocator.c
HEADERS  := include/engine.h core/internal.h

ifeq ($(OS),Windows_NT)
	EXE := .exe
else
	EXE :=
endif

DEMO_BIN  := exam_demo$(EXE)
BENCH_BIN := exam_bench$(EXE)

# Detect POSIX shell (Linux, macOS, MSYS2/Git Bash) vs native Windows cmd.exe
ifneq ($(filter /%,$(SHELL)),)
	IS_POSIX_SHELL := 1
else ifdef MSYSTEM
	IS_POSIX_SHELL := 1
else
	IS_POSIX_SHELL := 0
endif

.PHONY: all demo bench run-demo run-bench clean

all: $(DEMO_BIN) $(BENCH_BIN)

demo: $(DEMO_BIN)

bench: $(BENCH_BIN)

$(DEMO_BIN): $(CORE_SRC) app/main.c $(HEADERS)
	$(CC) $(CFLAGS) $(CORE_SRC) app/main.c -o $(DEMO_BIN)

$(BENCH_BIN): $(CORE_SRC) app/bench.c $(HEADERS)
	$(CC) $(CFLAGS) $(CORE_SRC) app/bench.c -o $(BENCH_BIN)

run-demo: $(DEMO_BIN)
ifeq ($(IS_POSIX_SHELL),1)
	./$(DEMO_BIN)
else
	$(DEMO_BIN)
endif

run-bench: $(BENCH_BIN)
ifeq ($(IS_POSIX_SHELL),1)
	./$(BENCH_BIN)
else
	$(BENCH_BIN)
endif

clean:
ifeq ($(IS_POSIX_SHELL),1)
	rm -f $(DEMO_BIN) $(BENCH_BIN)
else
	-if exist $(DEMO_BIN) del /Q /F $(DEMO_BIN)
	-if exist $(BENCH_BIN) del /Q /F $(BENCH_BIN)
endif