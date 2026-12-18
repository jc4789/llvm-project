set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_library(tsukiApplyReplacements STATIC
  lib/Tooling/ApplyReplacements.cpp

  DEPENDS
  TsukiDriverOptions
)

tsuki_target_link_libraries(tsukiApplyReplacements
  PRIVATE
  tsukiAST
  tsukiBasic
  tsukiRewrite
  tsukiToolingCore
  tsukiToolingRefactoring
  )

include_directories(
  ${CMAKE_CURRENT_SOURCE_DIR}
  include
  )
add_subdirectory(tool)
