CFLAGS:=-O3 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wvla -march=native -mtune=native
TARGETS:=sync threads nonblocking select epoll io_uring

.PHONY: all
all: $(TARGETS)

.PHONY: clean
clean:
	rm -f $(TARGETS)

io_uring: LDLIBS+=-luring
