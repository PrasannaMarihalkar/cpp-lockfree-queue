# Contributing

Thanks for taking an interest in the project.

## Before opening a pull request

- Keep the strict SPSC ownership contract intact unless changing the public contract deliberately.
- Explain any memory-order change in terms of publication and slot reclamation.
- Add regression tests for correctness, lifetime, and exception behavior.
- Run the Release test suite and at least one sanitizer configuration.
- Do not present a benchmark speedup without documenting the hardware, compiler, flags, affinity, and workload.

## Local checks

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug \
  -DQUEUE_SANITIZER=address-undefined -DQUEUE_BUILD_BENCHMARKS=OFF
cmake --build build-asan --parallel
ctest --test-dir build-asan --output-on-failure
```

*(Note: `QUEUE_SANITIZER` flags are configured for GCC and Clang only; run `address-undefined` and `thread` separately.)*

Keep changes small enough that reviewers can reason about the concurrency invariants.
