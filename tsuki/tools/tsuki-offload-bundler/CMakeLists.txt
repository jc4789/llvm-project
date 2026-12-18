set(LLVM_LINK_COMPONENTS
  BinaryFormat
  Object
  Support
  TargetParser
  )

add_tsuki_tool(tsuki-offload-bundler
  TsukiOffloadBundler.cpp

  DEPENDS
  intrinsics_gen
  )

set(TSUKI_OFFLOAD_BUNDLER_LIB_DEPS
  tsukiBasic
  tsukiDriver
  )

tsuki_target_link_libraries(tsuki-offload-bundler
  PRIVATE
  ${TSUKI_OFFLOAD_BUNDLER_LIB_DEPS}
  )
