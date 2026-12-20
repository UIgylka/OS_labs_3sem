CC=gcc
CFLAGS=-O2 -Wall -Wextra -std=c11
all: test_allocator

test_allocator: test_allocator.o allocator_pow2.o allocator_buddy.o
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c allocator.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f *.o test_allocator

.PHONY: all clean