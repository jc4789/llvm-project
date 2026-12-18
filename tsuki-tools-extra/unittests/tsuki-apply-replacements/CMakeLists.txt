get_filename_component(TsukiApplyReplacementsLocation
  "${CMAKE_CURRENT_SOURCE_DIR}/../../tsuki-apply-replacements/include" REALPATH)
get_filename_component(CommonIncLocation
  "${CMAKE_CURRENT_SOURCE_DIR}/../include" REALPATH)
include_directories(
  ${TsukiApplyReplacementsLocation}
  ${CommonIncLocation}
  )

add_extra_unittest(TsukiApplyReplacementsTests
  ApplyReplacementsTest.cpp
  )

tsuki_target_link_libraries(TsukiApplyReplacementsTests
  PRIVATE
  tsukiBasic
  tsukiToolingCore
  tsukiToolingRefactoring
  )
target_link_libraries(TsukiApplyReplacementsTests
  PRIVATE
  tsukiApplyReplacements
  )
