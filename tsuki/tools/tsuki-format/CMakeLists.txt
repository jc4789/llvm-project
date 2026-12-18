set(LLVM_LINK_COMPONENTS support)

add_tsuki_tool(tsuki-format
  TsukiFormat.cpp
  )

set(TSUKI_FORMAT_LIB_DEPS
  tsukiBasic
  tsukiFormat
  tsukiRewrite
  tsukiToolingCore
  )

tsuki_target_link_libraries(tsuki-format
  PRIVATE
  ${TSUKI_FORMAT_LIB_DEPS}
  )

if( LLVM_LIB_FUZZING_ENGINE OR LLVM_USE_SANITIZE_COVERAGE )
  add_subdirectory(fuzzer)
endif()

install(FILES tsuki-format-bbedit.applescript
  DESTINATION "${CMAKE_INSTALL_DATADIR}/tsuki"
  COMPONENT tsuki-format)
install(PROGRAMS tsuki-format-diff.py
  DESTINATION "${CMAKE_INSTALL_DATADIR}/tsuki"
  COMPONENT tsuki-format)
install(FILES tsuki-format-sublime.py
  DESTINATION "${CMAKE_INSTALL_DATADIR}/tsuki"
  COMPONENT tsuki-format)
install(FILES tsuki-format.el
  DESTINATION "${CMAKE_INSTALL_DATADIR}/tsuki"
  COMPONENT tsuki-format)
install(FILES tsuki-format.py
  DESTINATION "${CMAKE_INSTALL_DATADIR}/tsuki"
  COMPONENT tsuki-format)
install(PROGRAMS git-tsuki-format
  DESTINATION "${CMAKE_INSTALL_BINDIR}"
  COMPONENT tsuki-format)

if (WIN32 AND NOT CYGWIN)
  install(PROGRAMS git-tsuki-format.bat
    DESTINATION "${CMAKE_INSTALL_BINDIR}"
    COMPONENT tsuki-format)
endif()
