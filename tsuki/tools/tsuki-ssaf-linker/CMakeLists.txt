set(LLVM_LINK_COMPONENTS
  Option
  Support
  TargetParser
  )

add_tsuki_tool(tsuki-ssaf-linker
  SSAFLinker.cpp
  )

tsuki_target_link_libraries(tsuki-ssaf-linker
  PRIVATE
  tsukiBasic
  tsukiScalableStaticAnalysisAnalyses
  tsukiScalableStaticAnalysisCore
  tsukiScalableStaticAnalysisSourceTransformation
  tsukiScalableStaticAnalysisTool
  )
