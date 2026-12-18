if(APPLE OR CMAKE_SYSTEM_NAME MATCHES "Linux" OR CMAKE_SYSTEM_NAME STREQUAL Windows)

  add_tsuki_unittest(DirectoryWatcherTests
    DirectoryWatcherTest.cpp
    TSUKI_LIBS
    tsukiDirectoryWatcher
    LINK_LIBS
    LLVMTestingSupport
    LLVM_COMPONENTS
    Support
    )

endif()
