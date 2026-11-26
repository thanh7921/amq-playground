.PHONY: debug release verify bench

debug:
	cmake --preset debug && cmake --build --preset debug -j

release:
	cmake --preset release && cmake --build --preset release -j

verify: debug
	./build/debug/verify

bench: release
	./build/release/bench_amq
