CC      := gcc
CFLAGS  := -std=c11 -Wall -Wextra -O2 -I../../additional-files
ROOT    := $(abspath ../..)
LDFLAGS := -L$(ROOT) -lallocator -Wl,-rpath,$(ROOT)

# liballocator.so's own install name is never set explicitly, so on
# macOS it's just the bare filename -- rpath doesn't apply to it there
# (unlike on Linux, where $ORIGIN/rpath in the main Makefile works via
# ELF semantics). DYLD_LIBRARY_PATH (macOS) / LD_LIBRARY_PATH (Linux)
# makes it find the .so at runtime on both.
RUNENV := DYLD_LIBRARY_PATH=$(ROOT) LD_LIBRARY_PATH=$(ROOT)

SRCS := $(wildcard *.c)
BINS := $(SRCS:.c=)

.PHONY: all clean run

all: $(BINS)

%: %.c
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

run: all
	@for b in $(BINS); do \
	    echo "== $$b =="; \
	    $(RUNENV) ./$$b; \
	    echo; \
	done

clean:
	rm -f $(BINS)
