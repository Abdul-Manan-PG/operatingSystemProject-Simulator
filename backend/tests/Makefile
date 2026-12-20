CC      = gcc
CFLAGS  = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -g -pthread -I../include -I../vendor
LDFLAGS = -pthread

CORE_SRC = ../src/memory.c ../src/alloc.c ../src/free.c ../src/queue.c \
           ../src/threads.c ../src/process.c ../src/stats.c ../src/events.c

TEST_BIN = test_foundation

all: $(TEST_BIN)

$(TEST_BIN): test_foundation.c $(CORE_SRC) ../include/memsim.h
	$(CC) $(CFLAGS) test_foundation.c $(CORE_SRC) -o $(TEST_BIN) $(LDFLAGS)

run: $(TEST_BIN)
	./$(TEST_BIN)

clean:
	rm -f $(TEST_BIN) *.o

.PHONY: all run clean
