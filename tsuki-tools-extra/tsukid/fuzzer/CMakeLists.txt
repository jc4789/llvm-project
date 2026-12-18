set(LLVM_LINK_COMPONENTS
  FuzzerCLI
  Support
  )

# This fuzzer runs on oss-fuzz, so keep it around even if it looks unreferenced.
add_llvm_fuzzer(tsukid-fuzzer
  tsukid-fuzzer.cpp
  DUMMY_MAIN FuzzerTsukidMain.cpp
  )

tsuki_target_link_libraries(tsukid-fuzzer
  PRIVATE
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiSema
  tsukiTooling
  tsukiToolingCore
  )
target_link_libraries(tsukid-fuzzer
  PRIVATE
  tsukiDaemon
  tsukiIncludeCleaner
  tsukidSupport
  )
