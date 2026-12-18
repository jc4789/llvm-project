set(LLVM_LINK_COMPONENTS
  support
  )

add_custom_target(TsukidXpcUnitTests)
add_unittest(TsukidXpcUnitTests TsukidXpcTests
  ConversionTests.cpp
  )

target_link_libraries(TsukidXpcTests
  PRIVATE
  tsukidXpcJsonConversions
  tsukiDaemon
  LLVMSupport
  LLVMTestingSupport
  )
