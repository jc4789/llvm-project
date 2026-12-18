add_tsuki_tool(
  tsukid-xpc-test-client
  TsukidXPCTestClient.cpp

  DEPENDS TsukidXPC
)

set(LLVM_LINK_COMPONENTS
    support
)

tsuki_target_link_libraries(tsukid-xpc-test-client
  PRIVATE
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiSema
  tsukiTooling
  tsukiToolingCore
)
target_link_libraries(tsukid-xpc-test-client
  PRIVATE
  tsukiDaemon
  tsukidXpcJsonConversions
)
