CC := clang
FLAGS := -g -Iinclude -std=c99 -Werror -Wall -Wextra -Wpedantic
SRC_DIR = src
BUILD_DIR := build
SRC := $(shell find src -name '*.c')
OBJS := $(patsubst src/%.c, $(BUILD_DIR)/%.o, $(SRC))

TARGET := main

.PHONY := clean run-server

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(FLAGS) $^ -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	mkdir -p $(BUILD_DIR)
	$(CC) $(FLAGS) -c $< -o $@

clean:
	rm -rf $(BUILD_DIR)
