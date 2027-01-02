CC := clang
CFLAGS := -Wall -Werror -Wextra -Iinclude -std=c11 -MMD -MP 
LDFLAGS := -pthread

SRC_DIR := src
BUILD_DIR := build
TARGET := server

SRCS := $(shell find $(SRC_DIR) -name '*.c')
OBJS := $(SRCS:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
DEPS := $(OBJS:.o=.d)

.PHONY: all debug tsan clean run

all: CFLAGS += -O2
all: $(TARGET)

debug: CFLAGS += -O0 -g -fsanitize=address,undefined
debug: LDFLAGS += -fsanitize=address,undefined
debug: $(TARGET)

tsan: CFLAGS += -O1 -g -fsanitize=thread
tsan: LDFLAGS += -fsanitize=thread
tsan: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $@ $(LDFLAGS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c 
	mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $@

run: all
	./$(TARGET)

clean:
	rm -rf $(BUILD_DIR)
	rm $(TARGET)

-include $(DEPS)
