add_llvm_library(PluginsOrder MODULE PluginsOrder.cpp PLUGIN_TOOL tsuki)

if(WIN32 OR CYGWIN)
  set(LLVM_LINK_COMPONENTS
    Support
  )
  tsuki_target_link_libraries(PluginsOrder PRIVATE
    tsukiAST
    tsukiFrontend
    )
endif()
