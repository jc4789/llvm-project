# Do this by hand instead of using add_llvm_utilities(), which
# tries to create a corresponding executable, which we don't want.
if (LLVM_ADD_NATIVE_VISUALIZERS_TO_SOLUTION)
  set(TSUKI_VISUALIZERS tsuki.natvis)
  add_custom_target(TsukiVisualizers SOURCES ${TSUKI_VISUALIZERS})
  set_target_properties(TsukiVisualizers PROPERTIES FOLDER "Tsuki/Misc")
endif()
