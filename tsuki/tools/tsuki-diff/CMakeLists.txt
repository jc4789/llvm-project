set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_executable(tsuki-diff
  TsukiDiff.cpp
  )

tsuki_target_link_libraries(tsuki-diff
  PRIVATE
  tsukiBasic
  tsukiFrontend
  tsukiSerialization
  tsukiTooling
  tsukiToolingASTDiff
  )
