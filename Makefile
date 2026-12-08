CC      := gcc
CFLAGS  := -std=c11 -Wall -Wextra -Wpedantic -g -fPIC
LDFLAGS := -Wl,-rpath,'$$ORIGIN'

SRC_DIR   := src
TEST_DIR  := additional-files

LIB     := liballocator.so
HARNESS := testharness

ANALYSIS_DIR := tools/analysis

.PHONY: all clean test analysis analysis-clean

all: $(LIB) $(HARNESS)

$(LIB): $(SRC_DIR)/allocator.c $(TEST_DIR)/allocator.h
	$(CC) $(CFLAGS) -I$(TEST_DIR) -shared -o $(LIB) $(SRC_DIR)/allocator.c

$(HARNESS): $(TEST_DIR)/testharness.c $(LIB)
	$(CC) -std=c11 -Wall -Wextra -Wpedantic -I$(TEST_DIR) \
	    $(TEST_DIR)/testharness.c -L. -lallocator $(LDFLAGS) \
	    -o $(HARNESS)

test: all
	@for f in $(TEST_DIR)/tests/*.test; do \
	    echo "== $$f =="; \
	    ./$(HARNESS) $$f || true; \
	done

analysis: all
	$(MAKE) -C $(ANALYSIS_DIR) run

analysis-clean:
	$(MAKE) -C $(ANALYSIS_DIR) clean

clean: analysis-clean
	rm -f $(LIB) $(HARNESS)
