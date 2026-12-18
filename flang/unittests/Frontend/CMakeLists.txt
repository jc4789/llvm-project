set(LLVM_LINK_COMPONENTS
  ${LLVM_TARGETS_TO_BUILD}
  TargetParser
  Core
)

add_flang_unittest(FlangFrontendTests
  CodeGenActionTest.cpp
  CompilerInstanceTest.cpp
  FrontendActionTest.cpp
)

target_link_libraries(FlangFrontendTests
  PRIVATE
  flangFrontend
  flangFrontendTool
  FortranLower
  FortranParser
  FortranSemantics
  FortranSupport
  FortranEvaluate
)

tsuki_target_link_libraries(FlangFrontendTests
  PRIVATE
  tsukiBasic
  tsukiOptions
)

mlir_target_link_libraries(FlangFrontendTests
  PRIVATE
  MLIRIR
)
