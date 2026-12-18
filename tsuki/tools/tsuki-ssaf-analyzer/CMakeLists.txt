set(LLVM_LINK_COMPONENTS
  Option
  Support
  TargetParser
  )

if(TSUKI_PLUGIN_SUPPORT)
  set(support_plugins SUPPORT_PLUGINS)
endif()

add_tsuki_tool(tsuki-ssaf-analyzer
  SSAFAnalyzer.cpp
  ${support_plugins}
  )

tsuki_target_link_libraries(tsuki-ssaf-analyzer
  PRIVATE
  tsukiBasic
  tsukiScalableStaticAnalysisAnalyses
  tsukiScalableStaticAnalysisCore
  tsukiScalableStaticAnalysisSourceTransformation
  tsukiScalableStaticAnalysisTool
  )

if(TSUKI_PLUGIN_SUPPORT)
  export_executable_symbols_for_plugins(tsuki-ssaf-analyzer)
endif()
