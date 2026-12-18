add_tsuki_library(tsukiTidyPlugin STATIC
  TsukiTidyPlugin.cpp

  LINK_LIBS
  tsukiTidy
  ${ALL_TSUKI_TIDY_CHECKS}

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyPlugin
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFrontend
  tsukiSema
  tsukiTooling
  )
