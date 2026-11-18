CC = gcc
CPPFLAGS += -Iinclude
CFLAGS = -std=c17 -O2 -g -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wstrict-prototypes
BUILD = build

ifeq ($(OS),Windows_NT)
EXE = .exe
LIB1 = $(BUILD)/labmath1.dll
LIB2 = $(BUILD)/labmath2.dll
LINKED_LIB = $(LIB1)
else
LIB1 = $(BUILD)/liblabmath1.so
LIB2 = $(BUILD)/liblabmath2.so
PIC = -fPIC
LINKED_LIB = -L$(BUILD) -llabmath1 -Wl,-rpath,'$$ORIGIN'
DYNAMIC_LIB = -ldl
endif

.PHONY: all run clean
all: $(LIB1) $(LIB2) $(BUILD)/linked$(EXE) $(BUILD)/dynamic$(EXE)

$(BUILD):
	mkdir -p $@

$(LIB1): src/library.c include/contracts.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PIC) -DLAB05_LIBRARY -DIMPLEMENTATION=1 -shared $(LDFLAGS) -o $@ $< -lm

$(LIB2): src/library.c include/contracts.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(PIC) -DLAB05_LIBRARY -DIMPLEMENTATION=2 -shared $(LDFLAGS) -o $@ $< -lm

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/linked$(EXE): $(BUILD)/linked.o $(BUILD)/console.o $(LIB1)
	$(CC) $(LDFLAGS) $(filter %.o,$^) $(LINKED_LIB) -o $@

$(BUILD)/dynamic$(EXE): $(BUILD)/dynamic.o $(BUILD)/console.o
	$(CC) $(LDFLAGS) $^ $(DYNAMIC_LIB) -o $@

run: all
	./$(BUILD)/dynamic$(EXE)

ifneq ($(OS),Windows_NT)
.PHONY: trace
trace: all
	mkdir -p artifacts
	printf '2 42\n' | strace -e trace=openat,mmap,munmap -o artifacts/linked.trace ./$(BUILD)/linked > artifacts/linked.out
	strace -e trace=openat,mmap,munmap -o artifacts/dynamic.trace ./$(BUILD)/dynamic < examples/commands.txt > artifacts/dynamic.out
endif

clean:
	rm -rf -- $(BUILD)

-include $(wildcard $(BUILD)/*.d)
