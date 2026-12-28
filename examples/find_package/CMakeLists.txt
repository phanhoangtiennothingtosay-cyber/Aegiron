cmake_minimum_required(VERSION 3.20)

project(MiniShieldFindPackageExample LANGUAGES CXX)

find_package(MiniShield 0.4 CONFIG REQUIRED)

add_executable(minishield_consumer ../consumer/main.cpp)
target_link_libraries(minishield_consumer PRIVATE MiniShield::MiniShield)
