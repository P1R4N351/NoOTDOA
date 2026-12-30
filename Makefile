CC     ?= cc
CFLAGS := -std=c11 -O2 -Wall -Wextra -Werror -Wconversion -Wno-sign-conversion -Iinclude
LIB    := -lm

.PHONY: all test p10 clean

all: build/nootdoa_test

build/nootdoa_test: src/nootdoa.c tests/nootdoa_test.c include/nootdoa.h
	@mkdir -p build
	$(CC) $(CFLAGS) src/nootdoa.c tests/nootdoa_test.c -o build/nootdoa_test $(LIB)

p10:
	@python3 -c 'import sys; lines=open("src/nootdoa.c").read().splitlines(); st=[k for k,l in enumerate(lines) if l=="{"]; en=[k for k,l in enumerate(lines) if l=="}"]; pairs=[(s, next((e for e in en if e>s), s)) for s in st]; [print(f"P10_LONG_FN line {s+1}: {e-s+1} lines") for s,e in pairs if e-s+1>60]; bad=sum(1 for s,e in pairs if e-s+1>60); print(f"P10_FN_LEN_CHECK bad={bad}"); sys.exit(1 if bad else 0)'

test: build/nootdoa_test p10
	./build/nootdoa_test

clean:
	rm -rf build

.PHONY: tx_test
tx_test:
	$(CC) -std=c11 -O1 -g -Wall -Wextra -Werror -Wpedantic -Wconversion -Wshadow -fsanitize=address,undefined -Iinclude src/softsim_gate.c src/nootdoa_ta_fusion.c tests/test_tx_variant.c -lm -o /tmp/NoOTDOA_tx_test
	/tmp/NoOTDOA_tx_test
	rm -f /tmp/NoOTDOA_tx_test
