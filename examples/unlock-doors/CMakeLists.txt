cmake_minimum_required(VERSION 3.21)
project(UnlockDoors CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "ViceHook plugins are x64 only")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")  # no VC++ redist needed

# The SDK folder of a ViceHook release zip; here the repository's own copy.
set(VICEHOOK_SDK "${CMAKE_SOURCE_DIR}/../../template/SDK" CACHE PATH "ViceHook SDK folder (inc/ and lib/)")

add_library(UnlockDoors SHARED src/plugin.cpp)
set_target_properties(UnlockDoors PROPERTIES SUFFIX ".asi")
target_include_directories(UnlockDoors PRIVATE "${VICEHOOK_SDK}/inc")
target_link_libraries(UnlockDoors PRIVATE "${VICEHOOK_SDK}/lib/ViceHook.lib")
target_compile_definitions(UnlockDoors PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(UnlockDoors PRIVATE /W4 /WX /utf-8 /EHsc)

# What it decides, tested with no game: build\Release\doors_test.exe
add_executable(doors_test tests/doors_test.cpp)
target_compile_options(doors_test PRIVATE /W4 /WX /utf-8 /EHsc)

# vhsim, the plugin simulator, in build/vhsim
if(EXISTS "${VICEHOOK_SDK}/sim/CMakeLists.txt")
  add_subdirectory("${VICEHOOK_SDK}/sim" vhsim-build)
endif()
