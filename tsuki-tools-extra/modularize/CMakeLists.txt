set(LLVM_LINK_COMPONENTS
  Option
  Support
  TargetParser
  )

add_tsuki_tool(modularize
  Modularize.cpp
  ModuleAssistant.cpp
  ModularizeUtilities.cpp
  CoverageChecker.cpp
  PreprocessorTracker.cpp

  DEPENDS
  TsukiDriverOptions
  )

tsuki_target_link_libraries(modularize
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiDriver
  tsukiOptions
  tsukiFrontend
  tsukiLex
  tsukiSerialization
  tsukiTooling
  )

install(TARGETS modularize
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        COMPONENT tsuki-extras)
