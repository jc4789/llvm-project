set(LLVM_LINK_COMPONENTS
  Option
  Support
  TargetParser
  )

if(TSUKI_PLUGIN_SUPPORT)
  set(support_plugins SUPPORT_PLUGINS)
endif()

add_tsuki_tool(tsuki-ssaf-format
  SSAFFormat.cpp
  ${support_plugins}
  )

tsuki_target_link_libraries(tsuki-ssaf-format
  PRIVATE
  tsukiBasic
  tsukiScalableStaticAnalysisAnalyses
  tsukiScalableStaticAnalysisCore
  tsukiScalableStaticAnalysisSourceTransformation
  tsukiScalableStaticAnalysisTool
  )

if(TSUKI_PLUGIN_SUPPORT)
  export_executable_symbols_for_plugins(tsuki-ssaf-format)
endif()
