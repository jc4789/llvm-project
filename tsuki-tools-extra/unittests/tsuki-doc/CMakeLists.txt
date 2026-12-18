set(LLVM_LINK_COMPONENTS
  support
  BitstreamReader
  FrontendOpenMP
  )

# Unittests need access to mustache template files, so we use a config file to
# inject those into a config.h header that can provide it to the unittests.
set(TSUKI_DOC_TEST_ASSET_DIR "${LLVM_RUNTIME_OUTPUT_INTDIR}/../share/tsuki-doc")
configure_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/config.h.cmake"
  "${CMAKE_CURRENT_BINARY_DIR}/config.h"
)

# The config.h file is in ${CMAKE_CURRENT_BINARY_DIR}, so add it to
# include_directories.
get_filename_component(TSUKI_DOC_SOURCE_DIR
  ${CMAKE_CURRENT_SOURCE_DIR}/../../tsuki-doc REALPATH)
include_directories(
  ${TSUKI_DOC_SOURCE_DIR}
  ${CMAKE_CURRENT_BINARY_DIR}
  )

add_extra_unittest(TsukiDocTests
  BitcodeTest.cpp
  TsukiDocTest.cpp
  GeneratorTest.cpp
  HTMLGeneratorTest.cpp
  MergeTest.cpp
  SerializeTest.cpp
  JSONGeneratorTest.cpp
  )

tsuki_target_link_libraries(TsukiDocTests
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiRewrite
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  )

target_link_libraries(TsukiDocTests
  PRIVATE
  tsukiDoc
  LLVMTestingSupport
  )
