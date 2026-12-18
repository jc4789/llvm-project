add_custom_target(ExtraToolsUnitTests)
set_target_properties(ExtraToolsUnitTests PROPERTIES FOLDER "Tsuki Tools Extra/Tests")

function(add_extra_unittest test_dirname)
  add_unittest(ExtraToolsUnitTests ${test_dirname} ${ARGN})
endfunction()

add_subdirectory(tsuki-apply-replacements)
add_subdirectory(tsuki-change-namespace)
add_subdirectory(tsuki-doc)
add_subdirectory(tsuki-include-fixer)
add_subdirectory(tsuki-move)
add_subdirectory(tsuki-query)
add_subdirectory(tsuki-tidy)
