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
  Plugins
  IRReader
  Object
  Option
  Support
  TargetParser
  CodeGen
  LTO
  FrontendOffloading
  )

set(LLVM_TARGET_DEFINITIONS LinkerWrapperOpts.td)
tablegen(LLVM LinkerWrapperOpts.inc -gen-opt-parser-defs)
add_public_tablegen_target(LinkerWrapperOpts)

if(NOT TSUKI_BUILT_STANDALONE)
  set(tablegen_deps intrinsics_gen LinkerWrapperOpts)
endif()

add_tsuki_tool(tsuki-linker-wrapper
  TsukiLinkerWrapper.cpp

  DEPENDS
  ${tablegen_deps}
  )

set(TSUKI_LINKER_WRAPPER_LIB_DEPS
  tsukiBasic
  )

target_link_libraries(tsuki-linker-wrapper
  PRIVATE
  ${TSUKI_LINKER_WRAPPER_LIB_DEPS}
  )

export_executable_symbols_for_plugins(tsuki-linker-wrapper)
