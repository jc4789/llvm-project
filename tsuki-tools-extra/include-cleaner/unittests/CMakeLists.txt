set(LLVM_LINK_COMPONENTS
  Support
  TestingSupport
  )

add_custom_target(TsukiIncludeCleanerUnitTests)
set_target_properties(TsukiIncludeCleanerUnitTests PROPERTIES FOLDER "Tsuki Tools Extra/Tests")
add_unittest(TsukiIncludeCleanerUnitTests TsukiIncludeCleanerTests
  AnalysisTest.cpp
  FindHeadersTest.cpp
  IncludeSpellerTest.cpp
  LocateSymbolTest.cpp
  RecordTest.cpp
  TypesTest.cpp
  WalkASTTest.cpp
)

target_include_directories(TsukiIncludeCleanerTests
  PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../lib)

tsuki_target_link_libraries(TsukiIncludeCleanerTests
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiFrontend
  tsukiFormat
  tsukiLex
  tsukiSerialization
  tsukiToolingInclusionsStdlib
  )

target_link_libraries(TsukiIncludeCleanerTests
  PRIVATE
  tsukiIncludeCleaner
  tsukiTesting
  LLVMTestingAnnotations
  LLVMTestingSupport
  )

