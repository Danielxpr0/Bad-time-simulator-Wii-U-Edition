# Build de desktop só para testar o núcleo do jogo sem tela.
# (O build para Wii U usa o Makefile do devkitPro, em outro arquivo.)
cmake_minimum_required(VERSION 3.10)
project(bts_core CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_library(bts_core src/core/timeline.cpp src/core/battle.cpp src/core/game.cpp)
add_executable(headless tests/headless.cpp)
target_link_libraries(headless bts_core)
