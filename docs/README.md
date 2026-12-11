# Documentation

[Project README](../README.md)

## Using bite-cpp

- [Installation](installation.md) — requirements, CMake, FetchContent, installed packages and ROS 2/colcon.
- [API reference](api.md) — codec APIs, size calculation, supported types, errors and guarantees.
- [Wire format](wire-format.md) — byte representations, field order, portability and compatibility policy.
- [Embedded verification](embedded.md) — ARM bare-metal toolchain, compile-only checks and integration limits.
- [Examples by use case](../examples/README.md#choose-an-example) — choose the appropriate API and complete program for your packet or storage model.
- [Safe decoding](api.md#validating-decoded-values) — check results and application-level validity before use.

## Developing bite-cpp

- [Development guide](development.md) — mise, CMake, tests, Sanitizer, Fuzzing, CI and consumer checks.
- [Benchmarks](benchmarks.md) — native speed, Cortex-M object size and stack usage.
- [Release guide](release.md) — release preparation, notes, archives and publication.
