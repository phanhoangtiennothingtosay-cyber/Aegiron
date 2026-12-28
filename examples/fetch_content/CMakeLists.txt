cmake_minimum_required(VERSION 3.20)

project(MiniShieldFetchContentExample LANGUAGES CXX)

include(FetchContent)

FetchContent_Declare(
    MiniShield
    GIT_REPOSITORY https://github.com/phanhoangtiennothingtosay-cyber/MiniShield.git
    GIT_TAG main
    GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(MiniShield)

add_executable(minishield_consumer ../consumer/main.cpp)
target_link_libraries(minishield_consumer PRIVATE MiniShield::MiniShield)
