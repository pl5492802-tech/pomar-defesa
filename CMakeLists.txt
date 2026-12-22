cmake_minimum_required(VERSION 3.25)
project(pomar_defesa CXX)

add_executable(default src/main.cpp src/video.cpp)
set_target_properties(default PROPERTIES CXX_STANDARD 20 CXX_EXTENSIONS ON)
target_include_directories(default PRIVATE src third_party)
xsdk_add_shaders(default src/jogo.vert src/jogo.frag)
xsdk_add_xex(default NAME "Pomar Defesa")
