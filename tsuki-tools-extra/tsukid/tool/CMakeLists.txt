# Needed by LLVM's CMake checks because this file defines multiple targets.
set(LLVM_OPTIONAL_SOURCES TsukidToolMain.cpp)

add_tsuki_library(tsukidMain STATIC
  TsukidMain.cpp
  Check.cpp

  # Disable PCH, gRPC adds -pthread.
  DISABLE_PCH_REUSE
  )

add_tsuki_tool(tsukid
  TsukidToolMain.cpp
  $<TARGET_OBJECTS:obj.tsukiDaemonTweaks>
  )

set(LLVM_LINK_COMPONENTS
  support
  )

set(TSUKID_XPC_LIBS "")
if(TSUKID_BUILD_XPC)
  list(APPEND TSUKID_XPC_LIBS "tsukidXpcJsonConversions" "tsukidXpcTransport")
endif()

tsuki_target_link_libraries(tsukidMain
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiTooling
  tsukiToolingSyntax
  )

target_link_libraries(tsukidMain
  PRIVATE
  tsukiTidy
  tsukiTidyUtils

  tsukiDaemon
  tsukidRemoteIndex
  tsukidSupport
  ${TSUKID_XPC_LIBS}
  )

tsuki_target_link_libraries(tsukid
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiLex
  tsukiSema
  tsukiToolingCore
  tsukiToolingRefactoring
  tsukiToolingSyntax
  )

target_link_libraries(tsukid
  PRIVATE
  tsukidMain
  tsukiDaemon
  tsukidSupport
  )
