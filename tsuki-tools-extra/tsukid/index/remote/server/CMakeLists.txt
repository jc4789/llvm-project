set(LLVM_LINK_COMPONENTS
  Support
  )
add_tsuki_executable(tsukid-index-server
  Server.cpp

  DEPENDS
  tsukidRemoteIndexProto
  tsukidRemoteIndexServiceProto

  # Disable PCH, gRPC adds -pthread.
  DISABLE_PCH_REUSE
  )

target_link_libraries(tsukid-index-server
  PRIVATE
  tsukiDaemon
  tsukidSupport

  tsukidMonitoringServiceProto
  tsukidRemoteIndexProto
  tsukidRemoteIndexServiceProto
  tsukidRemoteMarshalling

  ${REFLECTION_LIBRARY}
  )
