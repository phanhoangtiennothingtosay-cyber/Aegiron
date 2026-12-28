# MiniShield

MiniShield is a header-only C++20 library for application-level request admission control and host-integrated security policy enforcement.

> **Development status:** the current development line is v0.4.0. The API is still evolving; this is not a declaration of a stable v0.4.0 release.

## What it provides

- Per-client token-bucket rate limiting and bounded request-metadata checks.
- Bounded client tracking, atomic statistics, and optional event/timeline logging.
- A framework-neutral UI Bridge for host-owned GUI integrations.
- AIP templates, bounded synthetic decoy resources, and host-attested enforcement receipts.
- An additive WAF foundation with bounded request views, host-parser adapters, validation modules, policy evaluation, and optional audit integration.
- CMake target MiniShield::MiniShield, with install/export support and FetchContent integration.

MiniShield has no required third-party runtime dependencies.

## Security boundary

MiniShield is an application-layer building block, not a complete DDoS mitigation system. It does not provide sockets, HTTP wire parsing, TCP/TLS/QUIC, distributed rate limiting, or upstream network mitigation.

WAF adapters consume requests already parsed by the host HTTP stack. The host remains responsible for rejecting ambiguous wire framing, enforcing parser and streaming-body limits, authenticating client identity, and preventing application dispatch until required inspection has completed. Features such as SQLi/XSS signatures, multipart/file-upload inspection, and resumable streaming inspection are not part of the current WAF foundation.

AIP prompt templates are cooperative instructions, not enforcement. An enforcement receipt attests only to the access surfaces explicitly controlled and declared by the host adapter.

## Quick start

~~~cpp
#include <minishield/minishield.hpp>

int main() {
    ms::Shield shield;
    shield.rate_limit(30.0, 10.0)
          .max_clients(2048)
          .max_payload(1024U * 1024U)
          .max_headers(64)
          .max_target(8192);

    if (!shield.protect()) {
        return 1;
    }

    ms::RequestMetadata request{
        .payload_size = 512,
        .header_count = 8,
        .target_length = 120
    };

    return shield.admit("client-001", request) ? 0 : 2;
}
~~~

## Add MiniShield to a CMake project

### Installed package (find_package)

Build and install MiniShield:

~~~bash
cmake -S . -B build -DMINISHIELD_BUILD_TESTS=OFF
cmake --build build --parallel
cmake --install build --prefix "$HOME/.local"
~~~

Then consume the exported target:

~~~cmake
find_package(MiniShield 0.4 CONFIG REQUIRED)

add_executable(MyApp main.cpp)
target_link_libraries(MyApp PRIVATE MiniShield::MiniShield)
~~~

For non-default install locations, set CMAKE_PREFIX_PATH or MiniShield_DIR to the installation prefix or package directory.

### FetchContent

~~~cmake
include(FetchContent)

FetchContent_Declare(
    MiniShield
    GIT_REPOSITORY https://github.com/phanhoangtiennothingtosay-cyber/MiniShield.git
    GIT_TAG main
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(MiniShield)

add_executable(MyApp main.cpp)
target_link_libraries(MyApp PRIVATE MiniShield::MiniShield)
~~~

The repository example projects live in examples/find_package and examples/fetch_content. The test suite defaults to ON for a standalone MiniShield checkout and OFF when MiniShield is added as a subproject. For production builds, pin FetchContent to a reviewed release tag or immutable commit instead of a moving branch.

## Build and test MiniShield

Requires CMake 3.20 or newer and a C++20 compiler.

~~~bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 1

# Fast correctness suite; skips tests labelled "load".
ctest --test-dir build -LE load --output-on-failure

# Run the bounded synthetic load/throughput tests as well.
ctest --test-dir build -L load --output-on-failure

# Or run the complete suite.
ctest --test-dir build --output-on-failure
~~~

The 1,000,000-request localhost benchmark is UNIX-only and binds exclusively to 127.0.0.1. It is a finite local functional/throughput test, not an Internet-facing load test or evidence of DDoS mitigation.

### Sanitizers (GCC or Clang)

~~~bash
cmake -S . -B build-asan-ubsan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DMINISHIELD_ENABLE_ASAN=ON -DMINISHIELD_ENABLE_UBSAN=ON
cmake --build build-asan-ubsan --parallel 1
ctest --test-dir build-asan-ubsan -LE load --output-on-failure

cmake -S . -B build-tsan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DMINISHIELD_ENABLE_TSAN=ON
cmake --build build-tsan --parallel 1
ctest --test-dir build-tsan -LE load --output-on-failure
~~~

A passing ordinary test suite is not a sanitizer pass. Check CMake's configure output and compiler commands to confirm that the requested sanitizer instrumentation is enabled. The TSan runtime probe may explicitly fall back to an uninstrumented host build; such a fallback does not validate data-race freedom.

## Documentation

- API reference: docs/API_REFERENCE.md
- WAF integration and limitations: docs/WAF.md
- AIP integration and enforcement contract: docs/AIP.md
- UI Bridge integration: docs/UI_BRIDGE.md
- Version history: CHANGELOG.md

## License

Apache-2.0. See LICENSE.
