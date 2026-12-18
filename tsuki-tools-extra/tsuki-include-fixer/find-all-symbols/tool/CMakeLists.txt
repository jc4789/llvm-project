include_directories(${CMAKE_CURRENT_SOURCE_DIR}/..)

add_tsuki_tool(find-all-symbols
  FindAllSymbolsMain.cpp
  )

tsuki_target_link_libraries(find-all-symbols
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFrontend
  tsukiLex
  tsukiSerialization
  tsukiTooling
  )
target_link_libraries(find-all-symbols
  PRIVATE
  findAllSymbols
  )

install(PROGRAMS run-find-all-symbols.py
  DESTINATION "${CMAKE_INSTALL_DATADIR}/tsuki"
  COMPONENT find-all-symbols)
