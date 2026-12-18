set(LLVM_LINK_COMPONENTS
  ${LLVM_TARGETS_TO_BUILD}
  Core
  Option
  Support
  TargetParser
  )

set(LLVM_TARGET_DEFINITIONS Opts.td)
tablegen(LLVM Opts.inc -gen-opt-parser-defs)
add_public_tablegen_target(ScanDepsOptsTableGen)

add_tsuki_tool(tsuki-scan-deps
  TsukiScanDeps.cpp

  DEPENDS
  ScanDepsOptsTableGen
  GENERATE_DRIVER
  )

set(TSUKI_SCAN_DEPS_LIB_DEPS
  tsukiAST
  tsukiBasic
  tsukiDependencyScanning
  tsukiDriver
  tsukiFrontend
  tsukiLex
  tsukiSerialization
  tsukiTooling
  )

tsuki_target_link_libraries(tsuki-scan-deps
  PRIVATE
  ${TSUKI_SCAN_DEPS_LIB_DEPS}
  )

