if(TSUKI_TIDY_ENABLE_QUERY_BASED_CUSTOM_CHECKS)
  set(LLVM_LINK_COMPONENTS
    FrontendOpenMP
    support
  )

  add_tsuki_library(tsukiTidyCustomModule STATIC
    CustomTidyModule.cpp
    QueryCheck.cpp

    LINK_LIBS
    tsukiQuery
    tsukiTidy
    tsukiTidyBugproneModule
    tsukiTidyMiscModule
    tsukiTidyModernizeModule
    tsukiTidyPerformanceModule
    tsukiTidyReadabilityModule
    tsukiTidyUtils

    DEPENDS
    omp_gen
    TsukiDriverOptions
  )

  tsuki_target_link_libraries(tsukiTidyCustomModule
    PRIVATE
    tsukiAnalysis
    tsukiAST
    tsukiASTMatchers
    tsukiBasic
    tsukiDynamicASTMatchers
    tsukiFrontend
    tsukiLex
    tsukiSerialization
    tsukiTooling
  )
endif()
