add_tsuki_unittest(TsukiDependencyScanningTests
  DependencyScanningFilesystemTest.cpp
  InProcessModuleCacheTest.cpp
  TSUKI_LIBS
  tsukiDependencyScanning
  tsukiFrontend # For TextDiagnosticPrinter.
  LINK_LIBS
  LLVMTestingSupport
  LLVM_COMPONENTS
  ${LLVM_TARGETS_TO_BUILD}
  Option
  Support
  )
