add_tsuki_unittest(InstallAPITests
  HeaderFileTest.cpp
  FileListTest.cpp
  TSUKI_LIBS
  tsukiInstallAPI 
  LINK_LIBS
  LLVMTestingSupport
  )
