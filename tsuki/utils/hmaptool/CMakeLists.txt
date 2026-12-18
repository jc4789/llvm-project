option(TSUKI_INSTALL_HMAPTOOL "Install hmaptool" ON)

if(TSUKI_INSTALL_HMAPTOOL)
  install(PROGRAMS hmaptool DESTINATION "${TSUKI_TOOLS_INSTALL_DIR}" COMPONENT hmaptool)
endif()

add_custom_target(hmaptool ALL DEPENDS "hmaptool")
set_target_properties(hmaptool PROPERTIES FOLDER "Tsuki/Utils")

if(TSUKI_INSTALL_HMAPTOOL AND NOT LLVM_ENABLE_IDE)
  add_llvm_install_targets("install-hmaptool"
                           DEPENDS hmaptool
                           COMPONENT hmaptool)
endif()
