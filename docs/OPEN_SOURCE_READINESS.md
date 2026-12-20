# Open-Source Readiness Checklist

- **License**: MIT (`LICENSE`, `Copyright (c) 2026 Prasanna Marihalkar`). No unlicensed third-party code copied; zero external library dependencies.
- **Security & Privacy**:
  - Top-level GitHub Actions permissions limited to `contents: read`; `persist-credentials: false` on checkout.
  - Automated scan confirmed zero API keys, tokens, credentials, private SSH material, hostnames, usernames, or session UUIDs in publication files.
  - Hostnames, local paths, and `-fverbose-asm` comment paths redacted from `reports/performance/*/environment.txt` and `asm_probe.s`.
- **Line Endings & Permissions**: `.gitattributes` enforces LF on `*.sh`, `*.yml`, and `*.cmake*` files. Executable bits (`100755`) should be set on `scripts/*.sh` when committing from Windows.
- **Contributing**: See `CONTRIBUTING.md`.
- **Recommended GitHub Repository Metadata**:
  - Description: `C++17 bounded SPSC ring buffer with acquire-release synchronization, allocator-managed object lifetime, concurrency testing and reproducible performance experiments.`
  - Topics: `cpp`, `cpp17`, `concurrency`, `spsc`, `ring-buffer`, `atomics`, `memory-model`, `lock-free`, `linux`, `performance-engineering`
