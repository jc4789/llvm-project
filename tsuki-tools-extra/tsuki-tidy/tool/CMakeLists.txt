set(LLVM_LINK_COMPONENTS
  AllTargetsAsmParsers
  AllTargetsDescs
  AllTargetsInfos
  FrontendOpenMP
  TargetParser
  support
  )

# Needed by LLVM's CMake checks because this file defines multiple targets.
set(LLVM_OPTIONAL_SOURCES TsukiTidyMain.cpp TsukiTidyToolMain.cpp)

add_tsuki_library(tsukiTidyMain STATIC
  TsukiTidyMain.cpp

  LINK_LIBS
  tsukiTidy
  ${ALL_TSUKI_TIDY_CHECKS}

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyMain
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiTooling
  tsukiToolingCore
  )

# Support plugins.
if(TSUKI_PLUGIN_SUPPORT)
  set(support_plugins SUPPORT_PLUGINS)
endif()

add_tsuki_tool(tsuki-tidy
  TsukiTidyToolMain.cpp

  DEPENDS
  tsuki-resource-headers
  ${support_plugins}
  )
tsuki_target_link_libraries(tsuki-tidy
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiTooling
  tsukiToolingCore
  )
target_link_libraries(tsuki-tidy
  PRIVATE
  tsukiTidy
  tsukiTidyMain
  ${ALL_TSUKI_TIDY_CHECKS}
  )

if(TSUKI_PLUGIN_SUPPORT)
  export_executable_symbols_for_plugins(tsuki-tidy)
endif()

install(PROGRAMS tsuki-tidy-diff.py
  DESTINATION "${CMAKE_INSTALL_DATADIR}/tsuki"
  COMPONENT tsuki-tidy)
install(PROGRAMS run-tsuki-tidy.py
  DESTINATION "${CMAKE_INSTALL_BINDIR}"
  COMPONENT tsuki-tidy
  RENAME run-tsuki-tidy)
