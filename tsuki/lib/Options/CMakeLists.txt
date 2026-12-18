set(LLVM_LINK_COMPONENTS
  Option
  Support
)

add_tsuki_library(tsukiOptions
  DriverOptions.cpp
  OptionUtils.cpp
  
  DEPENDS
  TsukiDriverOptions
  # These generated headers are included transitively.
  target_parser_gen

  LINK_LIBS
  tsukiBasic
  ${system_libs}
)
