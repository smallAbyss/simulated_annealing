cmake_minimum_required(VERSION 3.10)
project(hooke_jeeves LANGUAGES CXX)

add_library(hooke_jeeves STATIC hooke_jeeves.cpp)
target_include_directories(hooke_jeeves PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_features(hooke_jeeves PUBLIC cxx_std_11)
