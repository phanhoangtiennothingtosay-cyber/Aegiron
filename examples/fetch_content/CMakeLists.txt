cmake_minimum_required(VERSION 3.20)

project(AegironFetchContentExample LANGUAGES CXX)

include(FetchContent)

FetchContent_Declare(
    Aegiron
    GIT_REPOSITORY https://github.com/phanhoangtiennothingtosay-cyber/Aegiron.git
    GIT_TAG main
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(Aegiron)

add_executable(aegiron_consumer ../consumer/main.cpp)
target_link_libraries(aegiron_consumer PRIVATE Aegiron::Aegiron)
