set(LLVM_LINK_COMPONENTS
  LineEditor
  Support
  )

add_tsuki_executable(dexp
  Dexp.cpp

  # Disable PCH, gRPC adds -pthread.
  DISABLE_PCH_REUSE
  )

tsuki_target_link_libraries(dexp
  PRIVATE
  tsukiBasic
  )
target_link_libraries(dexp
  PRIVATE
  tsukiDaemon
  tsukidRemoteIndex
  )
