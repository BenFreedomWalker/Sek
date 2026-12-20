CC ?= cc
CFLAGS ?= -std=c99 -O2 -Wall -Wextra -Wpedantic
CPPFLAGS ?= -Isrc

TARGET := build/sektor
SOURCES := src/main.c

.PHONY: all clean test
all: $(TARGET)

$(TARGET): $(SOURCES)
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(SOURCES) -o $@

test: $(TARGET)
	@sh tests/run.sh

clean:
	rm -rf build
