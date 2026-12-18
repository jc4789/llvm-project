set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_executable(tool-template
  ToolTemplate.cpp
  )

tsuki_target_link_libraries(tool-template
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFrontend
  tsukiTooling
  tsukiToolingRefactoring
  )
