# Aegiron

**Aegiron** is a header-only C++20 security library for application-level request admission, bounded resource checks, and host-integrated security policy enforcement.

> **Development status:** the current development line is **v0.4.0**. The API is evolving; this is not a declaration of a stable v0.4.0 release.

Aegiron was formerly named **Aegiron**. The repository has been renamed, while established source-level and CMake identifiers are retained for compatibility during the transition.

## What Aegiron provides

- **Request admission and rate limiting** — per-client token buckets, bounded request-metadata checks, and bounded client tracking.
- **Observability** — atomic statistics, event logging, and timeline diagnostics.
- **UI Bridge** — framework-neutral bindings for host-owned GUI controls and management snapshots.
- **AIP integration** — intervention templates, bounded synthetic decoy resources, and host-attested enforcement receipts.
- **WAF foundation** — bounded non-owning request views, host-parser adapter contracts for HTTP/1.1, HTTP/2, and HTTP/3, validation modules, deterministic policy evaluation, and optional audit integration.
- **Extensibility** — custom WAF modules and complete custom engine replacement through configuration-time interfaces.
- **CMake packaging** — install/export support and FetchContent integration.

The library has no required third-party runtime dependencies.

## Security boundary

Aegiron is an application-layer building block. It is **not** a complete DDoS mitigation system and does not provide sockets, HTTP wire parsing, TCP/TLS/QUIC, distributed rate limiting, or upstream network mitigation.

WAF adapters consume requests that have already been parsed by the host HTTP stack. The host application remains responsible for:

- Rejecting ambiguous or invalid wire framing in its HTTP parser.
- Enforcing parser, header, and streaming-body limits before buffering untrusted data.
- Authenticating the transport peer and establishing trustworthy client identity.
- Validating trusted-proxy configuration before accepting forwarded client metadata.
- Preventing application dispatch until all required inspection has completed.

The current WAF foundation does not include a full SQL injection, XSS, path-traversal, multipart, file-upload, or resumable streaming inspection rule set.

AIP templates are cooperative instructions, not enforcement. An enforcement receipt attests only to the access surfaces explicitly declared and controlled by the host adapter; it is not proof of universal isolation.

## Quick start

The public headers and namespace retain their established Aegiron identifiers for source compatibility.

```cpp
#include <aegiron/aegiron.hpp>

int main() {
    aegiron::Shield shield;

    shield.rate_limit(30.0, 10.0)
          .max_clients(2048)
          .max_payload(1024U * 1024U)
          .max_headers(64)
          .max_target(8192);

    if (!shield.protect()) {
        return 1;
    }

    aegiron::RequestMetadata request{
        .payload_size = 512,
        .header_count = 8,
        .target_length = 120
    };

    return shield.admit("client-001", request) ? 0 : 2;
}
```

## Add Aegiron to a CMake project

For compatibility, the exported package and target currently keep their original names: `Aegiron` and `Aegiron::Aegiron`.

### Installed package

Build and install Aegiron from its repository:

```bash
cmake -S . -B build -DAEGIRON_BUILD_TESTS=OFF
cmake --build build --parallel 1
cmake --install build --prefix "$HOME/.local"
```

Consume the installed package from another CMake project:

```cmake
find_package(Aegiron 0.4 CONFIG REQUIRED)

add_executable(MyApp main.cpp)
target_link_libraries(MyApp PRIVATE Aegiron::Aegiron)
```

For a non-default installation prefix, set `CMAKE_PREFIX_PATH` or `Aegiron_DIR` accordingly.

### FetchContent

```cmake
include(FetchContent)

FetchContent_Declare(
    Aegiron
    GIT_REPOSITORY https://github.com/phanhoangtiennothingtosay-cyber/Aegiron.git
    GIT_TAG main
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(Aegiron)

add_executable(MyApp main.cpp)
target_link_libraries(MyApp PRIVATE Aegiron::Aegiron)
```

For production use, pin FetchContent to a reviewed release tag or immutable commit instead of a moving branch.

The repository includes consumer examples in:

- `examples/find_package`
- `examples/fetch_content`

Tests default to ON for a standalone checkout and OFF when the project is consumed as a CMake subproject.

## Build and test

Requirements:

- CMake 3.20 or newer.
- A C++20 compiler: GCC, Clang/AppleClang, or MSVC.
- Ninja is recommended but not required.

Release build:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 1

# Correctness suite; excludes tests labelled "load".
ctest --test-dir build -LE load --output-on-failure

# Optional bounded synthetic load tests.
ctest --test-dir build -L load --output-on-failure

# Complete suite.
ctest --test-dir build --output-on-failure
```

The 1,000,000-request HTTP benchmark is a finite UNIX loopback test bound exclusively to `127.0.0.1`. It is intended for local functional and throughput measurement, not Internet-facing load generation or proof of DDoS mitigation.

### Sanitizers (GCC or Clang)

AddressSanitizer and UndefinedBehaviorSanitizer:

```bash
cmake -S . -B build-asan-ubsan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DAEGIRON_ENABLE_ASAN=ON -DAEGIRON_ENABLE_UBSAN=ON
cmake --build build-asan-ubsan --parallel 1
ctest --test-dir build-asan-ubsan -LE load --output-on-failure
```

ThreadSanitizer:

```bash
cmake -S . -B build-tsan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DAEGIRON_ENABLE_TSAN=ON
cmake --build build-tsan --parallel 1
ctest --test-dir build-tsan -LE load --output-on-failure
```

A passing ordinary test suite is not a sanitizer pass. Confirm that the compiler commands contain the requested instrumentation flags. If the TSan runtime probe falls back to an uninstrumented build, that run does not validate data-race freedom.

## Documentation

- [API reference](docs/API_REFERENCE.md)
- [WAF integration and limitations](docs/WAF.md)
- [AIP integration and enforcement contract](docs/AIP.md)
- [UI Bridge integration](docs/UI_BRIDGE.md)
- [Version history](CHANGELOG.md)
- [Contributor and coding-agent guidance](AGENTS.md)

## v0.4.0 API migration

The v0.4.0 development line uses Aegiron as the sole public naming scheme. This is an intentional source- and build-integration breaking change:

- Header root: `<aegiron/...>`; umbrella header: `<aegiron/aegiron.hpp>`.
- C++ namespace: `aegiron::`; the former `ms::` alias is not provided.
- CMake package and target: `Aegiron` and `Aegiron::Aegiron`.
- Build options: `AEGIRON_*`.

Consumers upgrading from v0.3.x must update include paths, namespace qualifiers, package names, target names, and build-option names. No old-name compatibility aliases are exported in v0.4.0.

## License

Apache-2.0. See [LICENSE](LICENSE).
