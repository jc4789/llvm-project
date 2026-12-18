add_tsuki_library(MLIRCIRTargetLowering
  CIRABIRewriteContext.cpp
  CIRCXXABI.cpp
  LowerModule.cpp
  LowerItaniumCXXABI.cpp
  TargetLoweringInfo.cpp
  Targets/AMDGPU.cpp
  Targets/NVPTX.cpp
  Targets/SPIRV.cpp

  DEPENDS
  tsukiBasic

  LINK_COMPONENTS
  TargetParser

  LINK_LIBS PUBLIC

  tsukiBasic
  MLIRABI
  MLIRIR
  MLIRPass
  MLIRDLTIDialect
  MLIRCIR
  MLIRCIRInterfaces
  MLIRLLVMDialect
)
