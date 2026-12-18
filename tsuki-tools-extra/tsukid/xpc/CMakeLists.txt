set(TSUKID_XPC_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(TSUKID_XPC_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake/modules")
include(CreateTsukidXPCFramework)

add_subdirectory(framework)
add_subdirectory(test-client)

set(LLVM_LINK_COMPONENTS
  Support
  )

# Needed by LLVM's CMake checks because this file defines multiple targets.
set(LLVM_OPTIONAL_SOURCES Conversion.cpp XPCTransport.cpp)

add_tsuki_library(tsukidXpcJsonConversions STATIC
  Conversion.cpp
  LINK_LIBS tsukiDaemon tsukidSupport
  )

add_tsuki_library(tsukidXpcTransport STATIC
  XPCTransport.cpp
  LINK_LIBS tsukiDaemon tsukidSupport tsukidXpcJsonConversions
  DEPENDS TsukiDriverOptions
  )
