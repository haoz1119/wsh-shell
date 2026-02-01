CC ?= cc
CFLAGS ?= -Wall -Wextra -Werror -pedantic -std=gnu18 -Iinclude
LDFLAGS ?=

SRC := src/wsh.c
OBJ := $(SRC:.c=.o)
BIN := wsh

.PHONY: all run clean

all: $(BIN)

$(BIN): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

src/%.o: src/%.c include/wsh.h
	$(CC) $(CFLAGS) -c -o $@ $<

run: $(BIN)
	./$(BIN)

clean:
	rm -f $(OBJ) $(BIN)
