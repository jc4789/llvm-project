# Creates the TsukidXPC framework.
macro(create_tsukid_xpc_framework target name)
  set(TSUKID_FRAMEWORK_LOCATION "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/${name}.framework")
  set(TSUKID_FRAMEWORK_OUT_LOCATION "${TSUKID_FRAMEWORK_LOCATION}/Versions/A")

  # Create the framework info PLIST.
  set(TSUKID_XPC_FRAMEWORK_NAME "${name}")
  configure_file(
    "${TSUKID_XPC_SOURCE_DIR}/cmake/Info.plist.in"
    "${TSUKID_XPC_BINARY_DIR}/${name}.Info.plist")

  set(TSUKID_XPC_SERVICE_NAME "tsukid")
  set(TSUKID_XPC_SERVICE_OUT_LOCATION
      "${TSUKID_FRAMEWORK_OUT_LOCATION}/XPCServices/${TSUKID_XPC_SERVICE_NAME}.xpc/Contents")

  # Create the XPC service info PLIST.
  set(TSUKID_XPC_SERVICE_BUNDLE_NAME "org.llvm.${TSUKID_XPC_SERVICE_NAME}")
  configure_file(
    "${TSUKID_XPC_SOURCE_DIR}/cmake/XPCServiceInfo.plist.in"
    "${TSUKID_XPC_BINARY_DIR}/${name}Service.Info.plist")

  # Create the custom command
  add_custom_command(OUTPUT ${TSUKID_FRAMEWORK_LOCATION}
    # Copy the PLIST.
    COMMAND ${CMAKE_COMMAND} -E copy
      "${TSUKID_XPC_BINARY_DIR}/${name}.Info.plist"
      "${TSUKID_FRAMEWORK_OUT_LOCATION}/Resources/Info.plist"

    # Copy the framework binary.
    COMMAND ${CMAKE_COMMAND} -E copy
       "$<TARGET_FILE:${target}>"
       "${TSUKID_FRAMEWORK_OUT_LOCATION}/${name}"

    # Copy the XPC Service PLIST.
    COMMAND ${CMAKE_COMMAND} -E copy
      "${TSUKID_XPC_BINARY_DIR}/${name}Service.Info.plist"
      "${TSUKID_XPC_SERVICE_OUT_LOCATION}/Info.plist"

    # Copy the Tsukid binary.
    COMMAND ${CMAKE_COMMAND} -E copy
      "$<TARGET_FILE:tsukid>"
      "${TSUKID_XPC_SERVICE_OUT_LOCATION}/MacOS/tsukid"

     COMMAND ${CMAKE_COMMAND} -E create_symlink "A"
     "${TSUKID_FRAMEWORK_LOCATION}/Versions/Current"

     COMMAND ${CMAKE_COMMAND} -E create_symlink
     "Versions/Current/Resources"
     "${TSUKID_FRAMEWORK_LOCATION}/Resources"

     COMMAND ${CMAKE_COMMAND} -E create_symlink
     "Versions/Current/XPCServices"
     "${TSUKID_FRAMEWORK_LOCATION}/XPCServices"

     COMMAND ${CMAKE_COMMAND} -E create_symlink
     "Versions/Current/${name}"
     "${TSUKID_FRAMEWORK_LOCATION}/${name}"

    DEPENDS
      "${TSUKID_XPC_BINARY_DIR}/${name}.Info.plist"
      "${TSUKID_XPC_BINARY_DIR}/${name}Service.Info.plist"
      tsukid
    COMMENT "Creating TsukidXPC framework"
    VERBATIM
  )

  add_custom_target(
    TsukidXPC
    DEPENDS
    ${target}
    ${TSUKID_FRAMEWORK_LOCATION}
  )

  set_property(
    TARGET TsukidXPC
    APPEND
    PROPERTY ADDITIONAL_CLEAN_FILES ${TSUKID_FRAMEWORK_LOCATION}
  )

  # tsukid is already signed as a standalone executable, so it must be forced.
  llvm_codesign(TsukidXPC BUNDLE_PATH "${TSUKID_FRAMEWORK_OUT_LOCATION}/XPCServices/${TSUKID_XPC_SERVICE_NAME}.xpc/" FORCE)
  # TsukidXPC library is already signed as a standalone library, so it must be forced.
  llvm_codesign(TsukidXPC BUNDLE_PATH "${TSUKID_FRAMEWORK_LOCATION}" FORCE)
endmacro(create_tsukid_xpc_framework)
