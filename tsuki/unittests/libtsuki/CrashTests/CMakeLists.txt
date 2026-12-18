# FIXME(#137855): Ideally we'd fold this into AllTsukiUnitTests, but it fails
# for unknown reasons. Until that is fixed, link it as a distinct gtest binary.
add_distinct_tsuki_unittest(libtsukiCrashTests
  LibtsukiCrashTest.cpp
  LINK_LIBS
  libtsuki
  )
