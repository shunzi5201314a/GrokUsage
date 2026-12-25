# Contributing to GrokUsage

Thanks for considering a contribution.

## Development setup

- Windows 10/11 x64
- Visual Studio 2022/2026 with MSVC and C++20
- CMake 3.20+
- Microsoft Edge WebView2 Runtime

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

On systems with Visual Studio 2022, use the Visual Studio 17 generator or
omit `-G` and let CMake select the latest installed generator.

## Pull requests

- Keep changes focused and update tests/docs when relevant.
- Run `ctest` before opening a PR.
- Never commit `userdata/`, build output, debug payloads, tokens, cookies or
  account information. See `SECURITY.md`.
- If changing an unofficial Grok/Cursor endpoint, keep parser changes isolated
  and add fixture-backed tests when possible.

The manual scripts under `tests/manual_*.py` need a desktop session, a running
debug build and synthetic/user-owned test data. Do not run them against
another person's account.
