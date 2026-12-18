set(LLVM_LINK_COMPONENTS
  Option
  Support
  )

set(link_libs
  tsukiScalableStaticAnalysisAnalyses
  tsukiScalableStaticAnalysisCore
  tsukiScalableStaticAnalysisFrontend
  tsukiScalableStaticAnalysisSourceTransformation
  tsukiBasic
  tsukiCodeGen
  tsukiDriver
  tsukiOptions
  tsukiExtractAPI
  tsukiFrontend
  tsukiRewriteFrontend
  )

set(deps)

if(TSUKI_ENABLE_CIR)
  list(APPEND deps
    MLIRBuiltinOpsIncGen
  )
  list(APPEND link_libs
    tsukiCIRFrontendAction
    MLIRCIRTransforms
    MLIRIR
    MLIRPass
    )
  list(APPEND deps
    MLIRBuiltinLocationAttributesIncGen
    MLIRBuiltinTypeInterfacesIncGen
    )

  include_directories(${LLVM_MAIN_SRC_DIR}/../mlir/include)
  include_directories(${CMAKE_BINARY_DIR}/tools/mlir/include)
endif()

if(TSUKI_ENABLE_STATIC_ANALYZER)
  list(APPEND link_libs
    tsukiStaticAnalyzerFrontend
    )
endif()

add_tsuki_library(tsukiFrontendTool
  ExecuteCompilerInvocation.cpp

  DEPENDS
  TsukiDriverOptions
  ${deps}

  LINK_LIBS
  ${link_libs}
  )

if(TSUKI_ENABLE_CIR)
  target_include_directories(tsukiFrontendTool PRIVATE ${LLVM_MAIN_SRC_DIR}/../mlir/include)
  target_include_directories(tsukiFrontendTool PRIVATE ${CMAKE_BINARY_DIR}/tools/mlir/include)
endif()
