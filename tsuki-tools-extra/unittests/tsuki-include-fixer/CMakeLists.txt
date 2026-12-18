set(LLVM_LINK_COMPONENTS
  support
  )

get_filename_component(INCLUDE_FIXER_SOURCE_DIR
  ${CMAKE_CURRENT_SOURCE_DIR}/../../tsuki-include-fixer REALPATH)
include_directories(
  ${INCLUDE_FIXER_SOURCE_DIR}
  )

# We'd like to tsuki/unittests/Tooling/RewriterTestContext.h in the test.
include_directories(${TSUKI_SOURCE_DIR})

add_extra_unittest(TsukiIncludeFixerTests
  IncludeFixerTest.cpp
  FuzzySymbolIndexTests.cpp
  )

tsuki_target_link_libraries(TsukiIncludeFixerTests
  PRIVATE
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiRewrite
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  )
target_link_libraries(TsukiIncludeFixerTests
  PRIVATE
  tsukiIncludeFixer
  findAllSymbols
  )

add_subdirectory(find-all-symbols)
