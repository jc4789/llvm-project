set(LLVM_LINK_COMPONENTS
  Core
  ipo
  Linker
  Support
  )

get_property(dialect_libs GLOBAL PROPERTY MLIR_DIALECT_LIBS)

add_tsuki_library(tsukiCIRFrontendAction
  CIRGenAction.cpp

  DEPENDS
  MLIRCIROpsIncGen
  MLIRCIROpInterfacesIncGen
  MLIRBuiltinOpsIncGen

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiFrontend
  tsukiCIR
  tsukiCIRLoweringCommon
  tsukiCIRLoweringDirectToLLVM
  tsukiCodeGen
  MLIRCIR
  MLIRIR
  )
