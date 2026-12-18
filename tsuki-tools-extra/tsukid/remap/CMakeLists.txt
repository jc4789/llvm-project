set(LLVM_LINK_COMPONENTS
    Support
    )

add_tsuki_executable(tsukid-remap
  RemapMain.cpp
  )

tsuki_target_link_libraries(tsukid-remap
  PRIVATE
  tsukiBasic
  )
target_link_libraries(tsukid-remap
  PRIVATE
  tsukiDaemon
  tsukidSupport
  )
