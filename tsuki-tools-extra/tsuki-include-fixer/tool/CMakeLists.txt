include_directories(${CMAKE_CURRENT_SOURCE_DIR}/..)

add_tsuki_tool(tsuki-include-fixer
  TsukiIncludeFixer.cpp
  )

tsuki_target_link_libraries(tsuki-include-fixer
  PRIVATE
  tsukiBasic
  tsukiFormat
  tsukiFrontend
  tsukiRewrite
  tsukiSerialization
  tsukiTooling
  tsukiToolingCore
  )
target_link_libraries(tsuki-include-fixer
  PRIVATE
  tsukiIncludeFixer
  findAllSymbols
  )

install(FILES tsuki-include-fixer.el
  DESTINATION "${CMAKE_INSTALL_DATADIR}/tsuki"
  COMPONENT tsuki-include-fixer)
install(FILES tsuki-include-fixer.py
  DESTINATION "${CMAKE_INSTALL_DATADIR}/tsuki"
  COMPONENT tsuki-include-fixer)
