# The interpreter can throw an exception from user input. The test binary needs
# to be compiled with exception support to catch the thrown exception.
set(LLVM_REQUIRES_EH ON)
set(LLVM_REQUIRES_RTTI ON)

add_distinct_tsuki_unittest(TsukiReplInterpreterExceptionTests
  InterpreterExceptionTest.cpp
  EXPORT_SYMBOLS

  TSUKI_LIBS
  tsukiAST
  tsukiBasic
  tsukiInterpreter
  tsukiFrontend

  LLVM_COMPONENTS
  ${LLVM_TARGETS_TO_BUILD}
  Core
  OrcJIT
  Support
  )

llvm_update_compile_flags(TsukiReplInterpreterExceptionTests)
add_dependencies(TsukiReplInterpreterExceptionTests tsuki-resource-headers)
