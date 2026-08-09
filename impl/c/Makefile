CC = cc
SRC_DIR = src
BIN_DIR = bin

SOURCES = $(wildcard $(SRC_DIR)/*.c)
OBJECTS = $(SOURCES:$(SRC_DIR)/%.c=$(BIN_DIR)/%.o)
DEBUG_OBJECTS = $(SOURCES:$(SRC_DIR)/%.c=$(BIN_DIR)/debug/%.o)

WARN = -Wall -Wextra -Werror
CFLAGS_RELEASE = -std=c11 $(WARN) -O2
CFLAGS_DEBUG = -std=c11 $(WARN) -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer
LDFLAGS_DEBUG = -fsanitize=address,undefined

.PHONY: all debug clean

all: $(BIN_DIR)/runner

$(BIN_DIR)/runner: $(OBJECTS)
	$(CC) $(CFLAGS_RELEASE) -o $@ $(OBJECTS)

$(BIN_DIR)/%.o: $(SRC_DIR)/%.c | $(BIN_DIR)
	$(CC) $(CFLAGS_RELEASE) -c -o $@ $<

debug: $(BIN_DIR)/runner-debug

$(BIN_DIR)/runner-debug: $(DEBUG_OBJECTS)
	$(CC) $(CFLAGS_DEBUG) $(LDFLAGS_DEBUG) -o $@ $(DEBUG_OBJECTS)

$(BIN_DIR)/debug/%.o: $(SRC_DIR)/%.c | $(BIN_DIR)/debug
	$(CC) $(CFLAGS_DEBUG) -c -o $@ $<

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(BIN_DIR)/debug:
	mkdir -p $(BIN_DIR)/debug

clean:
	rm -rf $(BIN_DIR)
