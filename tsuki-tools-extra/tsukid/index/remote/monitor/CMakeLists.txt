set(LLVM_LINK_COMPONENTS
  Support
  )
add_tsuki_executable(tsukid-index-server-monitor
  Monitor.cpp

  DEPENDS
  tsukidRemoteIndexServiceProto

  # Disable PCH, gRPC adds -pthread.
  DISABLE_PCH_REUSE
  )

target_link_libraries(tsukid-index-server-monitor
  PRIVATE
  tsukiBasic
  tsukidSupport

  tsukidMonitoringServiceProto
  tsukidRemoteIndexServiceProto
  )
