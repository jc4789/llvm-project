# Determine if the compiler has GCC-compatible command-line syntax.

if(NOT DEFINED LLVM_COMPILER_IS_GCC_COMPATIBLE)
  # CMake gives every compiler the identification of the command-line syntax it accepts.
  if("${CMAKE_CXX_COMPILER_FRONTEND_VARIANT}" STREQUAL "GNU")
    set(LLVM_COMPILER_IS_GCC_COMPATIBLE ON)
  else()
    set(LLVM_COMPILER_IS_GCC_COMPATIBLE OFF)
  endif()
endif()
