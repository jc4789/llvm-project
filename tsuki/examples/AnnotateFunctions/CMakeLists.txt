add_llvm_library(AnnotateFunctions MODULE AnnotateFunctions.cpp PLUGIN_TOOL tsuki)

if(WIN32 OR CYGWIN)
  set(LLVM_LINK_COMPONENTS
    Support
  )
  tsuki_target_link_libraries(AnnotateFunctions PRIVATE
    tsukiAST
    tsukiBasic
    tsukiFrontend
    tsukiLex
    )
endif()
