# The phase 0 probe (probe.cpp). Configured with tools/release/windows-cross/clang-cl.cmake;
# its link line copies the runtime's Windows one (runtime/CMakeLists.txt) so a failure here
# predicts a failure there.
cmake_minimum_required(VERSION 3.20)
project(cz_cross_probe CXX RC)

add_executable(cz_cross_probe probe.cpp probe.rc)
set_target_properties(cz_cross_probe PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
target_compile_options(cz_cross_probe PRIVATE /EHsc)
target_compile_definitions(cz_cross_probe PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
set_source_files_properties(probe.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../../icon/cz_runtime.ico")
target_link_libraries(cz_cross_probe PRIVATE onecore dbghelp synchronization ole32 version)

# The runtime's compiler-rt lookup, word for word: a probe that found the library another
# way would not prove the runtime's glob finds it.
get_filename_component(CZ_LLVM_BIN "${CMAKE_CXX_COMPILER}" DIRECTORY)
file(GLOB CZ_CLANG_RT "${CZ_LLVM_BIN}/../lib/clang/*/lib/windows/clang_rt.builtins-x86_64.lib")
if(NOT CZ_CLANG_RT)
    message(FATAL_ERROR "clang_rt.builtins-x86_64.lib not found under ${CZ_LLVM_BIN}/../lib/clang/")
endif()
list(GET CZ_CLANG_RT 0 CZ_CLANG_RT_LIB)
message(STATUS "compiler-rt builtins: ${CZ_CLANG_RT_LIB}")
target_link_libraries(cz_cross_probe PRIVATE "${CZ_CLANG_RT_LIB}")
