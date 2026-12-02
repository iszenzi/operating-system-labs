CC = gcc
CPPFLAGS += -Iinclude -D_POSIX_C_SOURCE=200809L
CFLAGS = -std=c17 -O2 -g -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes
LDLIBS += -lzmq -pthread
BUILD = build

ifeq ($(OS),Windows_NT)
EXE = .exe
endif

COMMON = $(BUILD)/messages.o $(BUILD)/platform.o
CONTROLLER = $(BUILD)/controller.o $(BUILD)/server.o $(COMMON)
WORKER = $(BUILD)/worker.o $(COMMON)

.PHONY: all run clean
all: $(BUILD)/controller$(EXE) $(BUILD)/worker$(EXE)

$(BUILD)/controller$(EXE): $(CONTROLLER)
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(BUILD)/worker$(EXE): $(WORKER)
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -pthread -MMD -MP -c $< -o $@

$(BUILD):
	mkdir -p $@

run: all
	./$(BUILD)/controller$(EXE)

ifneq ($(OS),Windows_NT)
.PHONY: trace
trace: all
	mkdir -p artifacts
	strace -f -e trace=%process,%network,prctl -o artifacts/nodes.trace ./$(BUILD)/controller < examples/commands.txt > artifacts/nodes.out
endif

clean:
	rm -rf -- $(BUILD)

-include $(wildcard $(BUILD)/*.d)
