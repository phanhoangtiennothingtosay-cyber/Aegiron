cmake_minimum_required(VERSION 3.20)

project(Aegiron
    VERSION 0.4.0
    DESCRIPTION "A minimal, zero-dependency C++20 request protection library"
    LANGUAGES CXX
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

add_library(Aegiron INTERFACE)
add_library(Aegiron::Aegiron ALIAS Aegiron)
target_include_directories(Aegiron INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_compile_features(Aegiron INTERFACE cxx_std_20)

# Keep an embedding application's default build free of Aegiron test targets.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(_AEGIRON_BUILD_TESTS_DEFAULT ON)
else()
    set(_AEGIRON_BUILD_TESTS_DEFAULT OFF)
endif()
option(AEGIRON_BUILD_TESTS "Build Aegiron tests" ${_AEGIRON_BUILD_TESTS_DEFAULT})
unset(_AEGIRON_BUILD_TESTS_DEFAULT)

option(AEGIRON_ENABLE_ASAN "Build tests with AddressSanitizer" OFF)
option(AEGIRON_ENABLE_UBSAN "Build tests with UndefinedBehaviorSanitizer" OFF)
option(AEGIRON_ENABLE_TSAN "Build tests with ThreadSanitizer" OFF)

if(AEGIRON_ENABLE_TSAN AND (AEGIRON_ENABLE_ASAN OR AEGIRON_ENABLE_UBSAN))
    message(FATAL_ERROR "TSan cannot be combined with ASan or UBSan in this configuration.")
endif()

if(AEGIRON_BUILD_TESTS)
    enable_testing()
    find_package(Threads REQUIRED)

    add_executable(aegiron_tests tests/test_main.cpp)
    target_link_libraries(aegiron_tests PRIVATE Aegiron Threads::Threads)
    add_executable(aegiron_aip_tests tests/test_aip.cpp)
    target_link_libraries(aegiron_aip_tests PRIVATE Aegiron Threads::Threads)
    add_executable(aegiron_ui_tests tests/test_ui.cpp)
    target_link_libraries(aegiron_ui_tests PRIVATE Aegiron Threads::Threads)
    add_executable(aegiron_waf_tests tests/test_waf.cpp)
    target_link_libraries(aegiron_waf_tests PRIVATE Aegiron Threads::Threads)
    add_executable(aegiron_proxy_tests tests/test_proxy.cpp)
    target_link_libraries(aegiron_proxy_tests PRIVATE Aegiron Threads::Threads)
    add_executable(aegiron_load_10k_tests tests/test_load_10k.cpp)
    target_link_libraries(aegiron_load_10k_tests PRIVATE Aegiron Threads::Threads)

    if(UNIX)
        add_executable(aegiron_localhost_load_1m_tests tests/test_load_localhost_1m.cpp)
        target_link_libraries(aegiron_localhost_load_1m_tests PRIVATE Aegiron Threads::Threads)
    endif()

    # Synthetic load/throughput executables remain outside sanitizer instrumentation.
    set(AEGIRON_SANITIZER_TARGETS
        aegiron_tests aegiron_aip_tests aegiron_ui_tests
        aegiron_waf_tests aegiron_proxy_tests
    )

    if(AEGIRON_ENABLE_ASAN OR AEGIRON_ENABLE_UBSAN)
        if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
            message(FATAL_ERROR "ASan/UBSan requires GCC or Clang.")
        endif()
        set(_AEGIRON_SANITIZER_FLAGS)
        if(AEGIRON_ENABLE_ASAN)
            list(APPEND _AEGIRON_SANITIZER_FLAGS -fsanitize=address)
        endif()
        if(AEGIRON_ENABLE_UBSAN)
            list(APPEND _AEGIRON_SANITIZER_FLAGS -fsanitize=undefined)
        endif()
        foreach(test_target IN LISTS AEGIRON_SANITIZER_TARGETS)
            target_compile_options(${test_target} PRIVATE
                ${_AEGIRON_SANITIZER_FLAGS} -fno-omit-frame-pointer -g)
            target_link_options(${test_target} PRIVATE ${_AEGIRON_SANITIZER_FLAGS})
        endforeach()
        message(STATUS "Aegiron ASan/UBSan instrumentation enabled")
    endif()

    if(AEGIRON_ENABLE_TSAN)
        if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
            include(CheckCXXSourceRuns)
            set(_AEGIRON_SAVED_REQUIRED_FLAGS "${CMAKE_REQUIRED_FLAGS}")
            set(_AEGIRON_SAVED_REQUIRED_LINK_OPTIONS "${CMAKE_REQUIRED_LINK_OPTIONS}")
            set(_AEGIRON_SAVED_REQUIRED_LIBRARIES "${CMAKE_REQUIRED_LIBRARIES}")
            string(APPEND CMAKE_REQUIRED_FLAGS " -fsanitize=thread -fno-omit-frame-pointer -g")
            list(APPEND CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=thread")
            set(CMAKE_REQUIRED_LIBRARIES Threads::Threads)
            check_cxx_source_runs([=[
                #include <atomic>
                #include <thread>
                #include <vector>
                int main() {
                    std::atomic<int> completed{0};
                    std::vector<std::thread> workers;
                    for (int i = 0; i < 4; ++i) {
                        workers.emplace_back([&completed] {
                            for (int n = 0; n < 100; ++n)
                                completed.fetch_add(1, std::memory_order_relaxed);
                        });
                    }
                    for (auto& worker : workers) worker.join();
                    return completed.load(std::memory_order_relaxed) == 400 ? 0 : 1;
                }
            ]=] AEGIRON_TSAN_RUNTIME_WORKS)
            set(CMAKE_REQUIRED_FLAGS "${_AEGIRON_SAVED_REQUIRED_FLAGS}")
            set(CMAKE_REQUIRED_LINK_OPTIONS "${_AEGIRON_SAVED_REQUIRED_LINK_OPTIONS}")
            set(CMAKE_REQUIRED_LIBRARIES "${_AEGIRON_SAVED_REQUIRED_LIBRARIES}")
            if(AEGIRON_TSAN_RUNTIME_WORKS)
                message(STATUS "ThreadSanitizer runtime probe passed; enabling TSan instrumentation")
                foreach(test_target IN LISTS AEGIRON_SANITIZER_TARGETS)
                    target_compile_options(${test_target} PRIVATE
                        -fsanitize=thread -fno-omit-frame-pointer -g)
                    target_link_options(${test_target} PRIVATE -fsanitize=thread)
                endforeach()
            else()
                message(WARNING
                    "ThreadSanitizer was requested, but its runtime smoke test could not "
                    "execute successfully on this host. Building and running the test "
                    "suite WITHOUT TSan instrumentation. This validates normal behavior, "
                    "not data-race freedom. Use the project's Linux CI for TSan validation. "
                    "To retry the probe, clear AEGIRON_TSAN_RUNTIME_WORKS from the CMake cache."
                )
            endif()
        else()
            message(FATAL_ERROR "ThreadSanitizer requires GCC or Clang")
        endif()
    endif()

    add_test(NAME AegironTests COMMAND aegiron_tests)
    add_test(NAME AegironAIPTests COMMAND aegiron_aip_tests)
    add_test(NAME AegironUITests COMMAND aegiron_ui_tests)
    add_test(NAME AegironWAFTests COMMAND aegiron_waf_tests)
    add_test(NAME AegironProxyTests COMMAND aegiron_proxy_tests)
    add_test(NAME AegironLoad10kTests COMMAND aegiron_load_10k_tests)
    set_tests_properties(AegironLoad10kTests PROPERTIES LABELS "load;simulation")

    if(UNIX)
        add_test(NAME AegironLocalhostLoad1MTests COMMAND aegiron_localhost_load_1m_tests)
        set_tests_properties(AegironLocalhostLoad1MTests PROPERTIES LABELS "load;localhost")
    endif()
endif()

# Export an installable CMake package for find_package(Aegiron CONFIG).
set(AEGIRON_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/Aegiron")
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/AegironConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/AegironConfig.cmake"
    INSTALL_DESTINATION "${AEGIRON_INSTALL_CMAKEDIR}"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/AegironConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMajorVersion
)
install(TARGETS Aegiron EXPORT AegironTargets
    INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(DIRECTORY include/ DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(EXPORT AegironTargets FILE AegironTargets.cmake
    NAMESPACE Aegiron:: DESTINATION "${AEGIRON_INSTALL_CMAKEDIR}")
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/AegironConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/AegironConfigVersion.cmake"
    DESTINATION "${AEGIRON_INSTALL_CMAKEDIR}"
)
