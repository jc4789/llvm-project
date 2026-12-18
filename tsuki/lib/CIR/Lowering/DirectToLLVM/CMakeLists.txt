set(LLVM_LINK_COMPONENTS
  Core
  Support
  )

get_property(dialect_libs GLOBAL PROPERTY MLIR_DIALECT_LIBS)

add_tsuki_library(tsukiCIRLoweringDirectToLLVM
  LowerToLLVM.cpp
  LowerToLLVMIR.cpp

  DEPENDS
  CIRLowering
  MLIRCIREnumsGen
  MLIRCIROpsIncGen
  MLIRCIROpInterfacesIncGen

  LINK_LIBS
  tsukiCIRLoweringCommon
  ${dialect_libs}
  MLIRCIR
  MLIRCIRTargetLowering
  MLIRCIRTransforms
  MLIRBuiltinToLLVMIRTranslation
  MLIRLLVMToLLVMIRTranslation
  MLIROpenMPToLLVM
  MLIROpenMPToLLVMIRTranslation
  MLIROpenMPTransforms
  MLIRIR
  )

target_include_directories(tsukiCIRLoweringDirectToLLVM PRIVATE
  ${TSUKI_SOURCE_DIR}/lib/CIR/Dialect/Transforms/TargetLowering
  )
