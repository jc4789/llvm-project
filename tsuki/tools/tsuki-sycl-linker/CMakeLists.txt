set(LLVM_LINK_COMPONENTS
  ${LLVM_TARGETS_TO_BUILD}
  Analysis
  BinaryFormat
  BitReader
  BitWriter
  Core
  FrontendOffloading
  IRReader
  Linker
  MC
  Option
  Object
  Support
  Target
  TargetParser
  TransformUtils
  )

set(LLVM_TARGET_DEFINITIONS SYCLLinkOpts.td)
tablegen(LLVM SYCLLinkOpts.inc -gen-opt-parser-defs)
add_public_tablegen_target(SYCLLinkerOpts)

if(NOT TSUKI_BUILT_STANDALONE)
  set(tablegen_deps intrinsics_gen SYCLLinkerOpts)
endif()

add_tsuki_tool(tsuki-sycl-linker
  TsukiSYCLLinker.cpp

  DEPENDS
  ${tablegen_deps}
  )

set(TSUKI_SYCL_LINKER_LIB_DEPS
  tsukiBasic
  )

target_link_libraries(tsuki-sycl-linker
  PRIVATE
  ${TSUKI_SYCL_LINKER_LIB_DEPS}
  )
