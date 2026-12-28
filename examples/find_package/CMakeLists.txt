cmake_minimum_required(VERSION 3.20)

project(AegironFindPackageExample LANGUAGES CXX)

find_package(Aegiron 0.4 CONFIG REQUIRED)

add_executable(aegiron_consumer ../consumer/main.cpp)
target_link_libraries(aegiron_consumer PRIVATE Aegiron::Aegiron)
