set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_library(tsukiScalableStaticAnalysisSourceTransformation
  SARIFTransformationReportFormat.cpp
  TransformationRegistry.cpp
  YAMLSourceEditFormat.cpp

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiScalableStaticAnalysisCore
  tsukiToolingCore
  )
