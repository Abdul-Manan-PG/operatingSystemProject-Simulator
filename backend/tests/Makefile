CC            = gcc
CFLAGS        = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -g -pthread -I../include -I../vendor
VENDOR_CFLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -g -pthread -I../vendor
LDFLAGS       = -pthread

CORE_SRC = ../src/memory.c ../src/alloc.c ../src/free.c ../src/queue.c \
           ../src/threads.c ../src/process.c ../src/stats.c ../src/events.c

CJSON_OBJ = cJSON.o
TEST_BINS = test_foundation test_alloc test_free test_process_stats test_compact

all: $(TEST_BINS)

$(CJSON_OBJ): ../vendor/cJSON.c ../vendor/cJSON.h
	$(CC) $(VENDOR_CFLAGS) -c ../vendor/cJSON.c -o $(CJSON_OBJ)

test_foundation: test_foundation.c $(CORE_SRC) $(CJSON_OBJ) ../include/memsim.h
	$(CC) $(CFLAGS) test_foundation.c $(CORE_SRC) $(CJSON_OBJ) -o test_foundation $(LDFLAGS)

test_alloc: test_alloc.c $(CORE_SRC) $(CJSON_OBJ) ../include/memsim.h
	$(CC) $(CFLAGS) test_alloc.c $(CORE_SRC) $(CJSON_OBJ) -o test_alloc $(LDFLAGS)

test_free: test_free.c $(CORE_SRC) $(CJSON_OBJ) ../include/memsim.h
	$(CC) $(CFLAGS) test_free.c $(CORE_SRC) $(CJSON_OBJ) -o test_free $(LDFLAGS)

test_process_stats: test_process_stats.c $(CORE_SRC) $(CJSON_OBJ) ../include/memsim.h
	$(CC) $(CFLAGS) test_process_stats.c $(CORE_SRC) $(CJSON_OBJ) -o test_process_stats $(LDFLAGS)

test_compact: test_compact.c $(CORE_SRC) $(CJSON_OBJ) ../include/memsim.h
	$(CC) $(CFLAGS) test_compact.c $(CORE_SRC) $(CJSON_OBJ) -o test_compact $(LDFLAGS)

run: $(TEST_BINS)
	./test_foundation
	./test_alloc
	./test_free
	./test_process_stats
	./test_compact

clean:
	rm -f $(TEST_BINS) $(CJSON_OBJ) *.o

.PHONY: all run clean
