# Don't include this target in LLVMExports. FIXME: is there a cleaner way?
set(EXCLUDE_FROM_ALL ON)

# Not add_tsuki_library: this is not part of tsuki's public library interface.
# Unit tests should depend on this with target_link_libraries(), rather
# than with tsuki_target_link_libraries().
add_llvm_library(tsukiTesting
  CommandLineArgs.cpp
  TestAST.cpp

  BUILDTREE_ONLY

  LINK_COMPONENTS
  MC
  Support
  TargetParser
  )

tsuki_target_link_libraries(tsukiTesting
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiFrontend
  tsukiLex
  tsukiSerialization
  )

target_link_libraries(tsukiTesting
  PRIVATE
  llvm_gtest
  )
