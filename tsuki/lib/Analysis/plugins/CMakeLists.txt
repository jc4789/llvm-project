# Since these do not specify a specific PLUGIN_TOOL (which could be tsuki or
# tsuki-tidy), we cannot compile this unless the platform supports plugins with
# undefined symbols, and cannot use it unless the user has opted for tsuki plugins).
if(TSUKI_ENABLE_STATIC_ANALYZER AND TSUKI_PLUGIN_SUPPORT AND LLVM_ENABLE_PLUGINS)
  add_subdirectory(SampleAnalyzer)
  add_subdirectory(CheckerDependencyHandling)
  add_subdirectory(CheckerOptionHandling)
endif()
