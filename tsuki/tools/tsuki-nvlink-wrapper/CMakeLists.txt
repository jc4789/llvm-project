set(LLVM_LINK_COMPONENTS
  ${LLVM_TARGETS_TO_BUILD}
  BitWriter
  Core
  BinaryFormat
  MC
  Target
  TransformUtils
  Analysis
  Passes
  IRReader
  Object
  Option
  Support
  TargetParser
  CodeGen
  LTO
  )

set(LLVM_TARGET_DEFINITIONS NVLinkOpts.td)
tablegen(LLVM NVLinkOpts.inc -gen-opt-parser-defs)
add_public_tablegen_target(NVLinkWrapperOpts)

if(NOT TSUKI_BUILT_STANDALONE)
  set(tablegen_deps intrinsics_gen NVLinkWrapperOpts)
endif()

add_tsuki_tool(tsuki-nvlink-wrapper
  TsukiNVLinkWrapper.cpp

  DEPENDS
  ${tablegen_deps}
  )

set(TSUKI_NVLINK_WRAPPER_LIB_DEPS
  tsukiBasic
  )

target_link_libraries(tsuki-nvlink-wrapper
  PRIVATE
  ${TSUKI_NVLINK_WRAPPER_LIB_DEPS}
  )
