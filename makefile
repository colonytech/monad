cc       ?= cc
clang    ?= $(shell command -v /opt/homebrew/opt/llvm/bin/clang 2>/dev/null || command -v clang)
lean_bin ?= $(shell command -v lean 2>/dev/null || echo $(HOME)/.elan/bin/lean)

cflags   := -O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off
wflags   := --target=wasm32 -O3 -msimd128 -mbulk-memory -fno-builtin -nostdlib -ffp-contract=off -Wall -Wextra -Werror -Wl,--no-entry -Wl,--export-dynamic -Wl,--gc-sections

.PHONY: all lean wasm test bench clean

all: bin/monad wasm/monad.wasm

bin/monad: include/monad.h src/monad_core.c src/monad_cli.c
	@mkdir -p bin
	$(cc) $(cflags) src/monad_core.c src/monad_cli.c -o bin/monad.tmp && mv -f bin/monad.tmp bin/monad

wasm: wasm/monad.wasm

wasm/monad.wasm: include/monad.h src/monad_core.c
	@mkdir -p wasm
	$(clang) $(wflags) src/monad_core.c -o wasm/monad.wasm.tmp && mv -f wasm/monad.wasm.tmp wasm/monad.wasm

lean:
	@cd proofs/lean && \
	LEAN_PATH=. $(lean_bin) -DwarningAsError=true -o policy.olean policy.lean && \
	LEAN_PATH=. $(lean_bin) -DwarningAsError=true -o algebra.olean algebra.lean && \
	LEAN_PATH=. $(lean_bin) -DwarningAsError=true -o reverse_uno.olean reverse_uno.lean && \
	LEAN_PATH=. $(lean_bin) -DwarningAsError=true -o jolt_spec.olean jolt_spec.lean && \
	LEAN_PATH=. $(lean_bin) -DwarningAsError=true -o cavity_core.olean cavity_core.lean && \
	LEAN_PATH=. $(lean_bin) -DwarningAsError=true -o monad_spec.olean monad_spec.lean

test: bin/monad wasm/monad.wasm
	@echo "checking -o0 == -o3 == 0-import wasm bit-exact parity"
	@$(cc) -O0 -std=c11 -Wall -Wextra -Werror -ffp-contract=off src/monad_core.c src/monad_cli.c -o bin/monad_o0
	@o0=$$(./bin/monad_o0); o3=$$(./bin/monad); wa=$$(node bin/monad.mjs); rm -f bin/monad_o0; \
	echo "$$o3"; \
	test "$$o0" = "$$o3" && test "$$o3" = "$$wa" && echo "all monad parity gates pass"

bench: bin/monad
	@./bin/monad bench

clean:
	rm -f bin/monad bin/monad_o0 bin/*.tmp proofs/lean/*.olean

.PHONY: laws
laws: laws/lattice.c laws/lattice.inc
	@set -eu; d=$$(mktemp -d); trap 'rm -rf "$$d"' EXIT; \
	 cc -std=c11 -Wall -Wextra -Werror -ffp-contract=off -O3 -Ilaws laws/lattice.c -o "$$d/o3" -lm; \
	 cc -std=c11 -Wall -Wextra -Werror -ffp-contract=off -O0 -Ilaws laws/lattice.c -o "$$d/o0" -lm; \
	 cc -std=c11 -Wall -Wextra -Werror -ffp-contract=off -O2 -DGLEAN_TRUE -Ilaws laws/lattice.c -o "$$d/true" -lm; \
	 O3=$$("$$d/o3"); O0=$$("$$d/o0"); TR=$$("$$d/true" 2>"$$d/w.txt"); \
	 test "$$O3" = "$$O0" && test "$$O3" = "$$TR"; \
	 grep -Eq '^[0-9]+ numbers were asked for and 0 of them were wrong$$' "$$d/w.txt"; \
	 echo "$$O3"
