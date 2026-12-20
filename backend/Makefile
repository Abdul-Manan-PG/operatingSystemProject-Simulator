CC            = gcc
CFLAGS        = -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -g -pthread -Iinclude -Ivendor
VENDOR_CFLAGS = -std=c11 -D_POSIX_C_SOURCE=200809L -g -pthread -Ivendor
LDFLAGS       = -pthread

APP_SRC    = $(wildcard src/*.c) main.c
VENDOR_SRC = vendor/mongoose.c vendor/cJSON.c
APP_OBJ    = $(APP_SRC:.c=.o)
VENDOR_OBJ = $(VENDOR_SRC:.c=.o)

all: memsim

memsim: $(APP_OBJ) $(VENDOR_OBJ)
	$(CC) $(APP_OBJ) $(VENDOR_OBJ) -o $@ $(LDFLAGS)

src/%.o: src/%.c include/memsim.h
	$(CC) $(CFLAGS) -c $< -o $@

main.o: main.c include/memsim.h
	$(CC) $(CFLAGS) -c $< -o $@

vendor/%.o: vendor/%.c
	$(CC) $(VENDOR_CFLAGS) -c $< -o $@

tsan:
	$(CC) $(VENDOR_CFLAGS) -fsanitize=thread $(APP_SRC) $(VENDOR_SRC) -Iinclude -o memsim_tsan $(LDFLAGS)

asan:
	$(CC) $(VENDOR_CFLAGS) -fsanitize=address,undefined $(APP_SRC) $(VENDOR_SRC) -Iinclude -o memsim_asan $(LDFLAGS)

test:
	$(MAKE) -C tests run

clean:
	rm -f $(APP_OBJ) $(VENDOR_OBJ) memsim memsim_tsan memsim_asan
	$(MAKE) -C tests clean

.PHONY: all tsan asan test clean
