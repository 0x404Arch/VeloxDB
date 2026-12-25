# Industry Standards for Writing C++ (Mini Redis Project)

## Foundation

- **Language version:** Target C++20 (C++17 at minimum). Use C++23 features only if your compilers support them.
- **Guidelines:** Follow the [C++ Core Guidelines](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines) (Stroustrup and Sutter) for design. For formatting and naming, pick one established style (Google, LLVM, or Chromium) and enforce it with `clang-format` rather than arguing about it.
- **Build system:** CMake (modern, target-based). Use vcpkg or Conan if you need dependencies.

## Core language principles

- **RAII everywhere.** Resources like sockets, file descriptors, and memory should be owned by objects that clean up in their destructors. Wrap your `epoll` fd and client sockets in small RAII classes.
- **No raw `new`/`delete`.** Use `std::unique_ptr` by default, `shared_ptr` only when ownership is truly shared, and containers for everything else.
- **Rule of 0/5.** Prefer classes that need no custom special members. If you define one of destructor, copy, or move, think about all five.
- **Const-correctness, `enum class`, `[[nodiscard]]`, `override`, and `noexcept`** where they apply.
- **Non-owning views:** `std::string_view` and `std::span` instead of copying or passing pointer+length. This is especially valuable in your RESP parser.
- **Vocabulary types for errors:** `std::optional`, `std::variant`, and `std::expected` (C++23, or `tl::expected`). Decide on one consistent error-handling policy, for example no exceptions in the hot path.
- **Avoid macros, globals, and C-style casts.**
- **Value semantics and move semantics.** Know when copies happen and avoid accidental ones.

## Design principles

- **Separate layers:** network/event loop → protocol (RESP) parser → command dispatcher → storage engine → persistence. Each should be testable on its own.
- **Program to interfaces** so you can unit-test storage without sockets.
- **Start single-threaded with an event loop** (`epoll` on Linux, `kqueue` on macOS). This is how real Redis works, and it sidesteps most locking problems. Add I/O threads later if you want.
- **Keep headers minimal.** Forward declare, and use include guards or `#pragma once`.

## Tooling

This is what separates hobby code from professional code.

| Purpose | Tool |
| --- | --- |
| Formatting | clang-format |
| Static analysis | clang-tidy, cppcheck |
| Warnings | `-Wall -Wextra -Wpedantic -Werror` |
| Memory/UB/race bugs | AddressSanitizer, UBSan, ThreadSanitizer, Valgrind |
| Unit tests | GoogleTest or Catch2 |
| Fuzzing | libFuzzer or AFL++ (great for your RESP parser) |
| Benchmarks | Google Benchmark, plus real `redis-benchmark` against your server |
| Profiling | `perf`, flamegraphs |
| CI | GitHub Actions running build, tests, and sanitizers on every push |


> Write a good README with architecture notes, design decisions, and benchmark results.

## Features that make the project stand out

1. Implement real **RESP2** so `redis-cli` can connect to your server.
2. Commands: `GET`/`SET`/`DEL`/`EXPIRE`/`TTL`, then lists, hashes, and sets.
3. **Expiry:** lazy plus active.
4. **Custom hash table** with incremental rehashing, rather than just wrapping `std::unordered_map`.
5. **Persistence:** an AOF or snapshot.
6. Optionally sorted sets (skip list) and pub/sub.
7. A **benchmark comparison vs real Redis** with honest analysis of where you're slower and why.

---
