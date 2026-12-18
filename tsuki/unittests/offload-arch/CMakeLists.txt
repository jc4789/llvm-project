if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
  add_distinct_tsuki_unittest(OffloadArchTests
    OffloadArchTest.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../../tools/offload-arch/AMDGPUArchByHIP.cpp
    TSUKI_LIBS
      tsukiBasic
    LLVM_COMPONENTS
      Support
    )
endif()
