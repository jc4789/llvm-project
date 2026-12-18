# Basic tests have few LLVM and Tsuki dependencies, so linking it as a
# distinct target enables faster iteration times at low cost.
add_distinct_tsuki_unittest(BasicTests
  AtomicLineLoggerTest.cpp
  CharInfoTest.cpp
  DarwinSDKInfoTest.cpp
  DiagnosticTest.cpp
  FileEntryTest.cpp
  FileManagerTest.cpp
  LangOptionsTest.cpp
  LineOffsetMappingTest.cpp
  OffloadArchTest.cpp
  SanitizersTest.cpp
  SarifTest.cpp
  SourceManagerTest.cpp
  TSUKI_LIBS
  tsukiBasic
  tsukiLex
  LINK_LIBS
  LLVMTestingSupport
  LLVM_COMPONENTS
  Support
  TargetParser
  )
