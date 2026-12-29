# Design Decisions

Short records of the main design decisions and the reasons behind them.

This project is an educational simulator inspired by ISO 15883 concepts. It is
not certified medical software.

## DR-001: CMake with C++17 and strict warnings

**Decision:** Build with CMake, C++17 without compiler extensions, and
`-Wall -Wextra -Wpedantic` (`/W4` on MSVC).

**Why:** CMake works on the PC simulator, in CI and alongside the ESP32
toolchain. C++17 is supported by the ESP32 Arduino toolchain and gives
`constexpr`, `std::array` and `enum class` without needing dynamic allocation.
Turning off extensions keeps the code portable. Strict warnings catch suspicious
code early, which matters for control software.

**How:** The flags live in an `INTERFACE` target called `project_warnings` and
are linked only to our own targets, so third-party code such as GoogleTest is
built with its own settings.

**Alternatives:** Plain Makefiles (less portable), PlatformIO only (does not
suit the PC simulator and tests), `-Werror` (left out for now because a new
compiler version could break the build; it can be enabled in CI later).

## DR-002: GoogleTest via FetchContent

**Decision:** Use GoogleTest, fetched at configure time with `FetchContent` and
pinned to tag `v1.15.2`.

**Why:** GoogleTest is widely used, has good mocking support and works well with
CTest. `FetchContent` needs no manual install or git submodule, and pinning a
tag gives every machine the same version. GoogleTest is declared as `SYSTEM`
so warnings from its headers do not show up in our builds.

**Alternatives:** Catch2 or doctest (lighter, but less common in industrial
C++), a git submodule (more manual steps), a system-installed package (version
differs between machines).

**Trade-off:** The first configure needs network access.
