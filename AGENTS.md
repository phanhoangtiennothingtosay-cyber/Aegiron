# Repository guide for coding agents

## Project identity
- MiniShield is a header-only C++20 library for application-level request admission and host-integrated policy enforcement.
- Keep the public library free of required third-party runtime dependencies.
- The public CMake target is MiniShield::MiniShield.
- The current v0.4.0 line is development work, not a stable-release declaration.

## Before changing code
1. Read the relevant public headers, implementation headers, tests, and matching integration documentation.
2. Preserve existing public APIs and source compatibility unless the task explicitly authorizes a breaking change.
3. Prefer small, isolated changes. Keep modules and interfaces separable; do not collapse the project into a monolithic header.
4. Update regression tests, relevant docs, and CHANGELOG.md whenever behavior or public contracts change.

## Portability
- Target standard C++20 on GCC, Clang/AppleClang, and MSVC.
- Do not introduce compiler-specific extensions, POSIX-only APIs, or platform assumptions into portable public headers.
- Keep platform-specific test code behind explicit CMake conditions and test labels.
- Do not add a third-party dependency without explaining why it is needed and obtaining project-owner approval.

## Security invariants
- Fail closed when required configuration, module initialization, request metadata, or policy evaluation is invalid.
- Keep resource use bounded: avoid unbounded registries, queues, buffers, caches, and attacker-controlled allocations.
- Treat client identity and forwarded headers as untrusted until the host authenticates the transport peer and validates the trusted-proxy chain.
- WAF adapters consume host-parsed requests. Do not claim MiniShield parses HTTP wire data or replaces the host's HTTP parser.
- The host must reject ambiguous framing, enforce parser/streaming limits before buffering untrusted bodies, and prevent application dispatch until required inspection completes.
- AIP templates are cooperative instructions. An enforcement receipt covers only the exact access surfaces declared and controlled by the host.
- Do not describe MiniShield as a complete DDoS mitigation system or imply protection against volumetric traffic without upstream controls.

## Concurrency and lifecycle
- Preserve existing synchronization and object-lifetime contracts.
- Avoid invoking user callbacks while holding internal locks unless the API contract explicitly requires it.
- Add concurrency regression coverage when changing shared state, callback dispatch, logging, or shutdown behavior.
- Stop and join worker threads before destroying objects they access.

## Build and verification
Standalone Release build:

~~~bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 1
ctest --test-dir build --output-on-failure
~~~

Fast correctness suite and optional load tests:

~~~bash
ctest --test-dir build -LE load --output-on-failure
ctest --test-dir build -L load --output-on-failure
~~~

Sanitizer builds use the CMake options MINISHIELD_ENABLE_ASAN, MINISHIELD_ENABLE_UBSAN, and MINISHIELD_ENABLE_TSAN. Run sanitizer test suites with -LE load; do not claim sanitizer validation when the TSan runtime probe has fallen back to an uninstrumented build.

Verify both package consumption paths when changing CMake packaging:

- examples/find_package after installing MiniShield.
- examples/fetch_content with FetchContent; in CI, set FETCHCONTENT_SOURCE_DIR_MINISHIELD to the checkout under test.

The 1M HTTP test is a finite loopback-only test bound to 127.0.0.1. Do not replace it with uncontrolled traffic generation or external-target load tests.

## Repository hygiene
- Do not force-push, rewrite shared history, create a release/tag, or delete branches without explicit authorization.
- Before suggesting branch deletion, verify that its work was merged or is otherwise preserved.
- Keep README focused on the current project state; put historical version details in CHANGELOG.md.
