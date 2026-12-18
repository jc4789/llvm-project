if (DOXYGEN_FOUND)
  if (LLVM_ENABLE_DOXYGEN)
    set(abs_srcdir ${CMAKE_CURRENT_SOURCE_DIR})
    set(abs_builddir ${CMAKE_CURRENT_BINARY_DIR})

    if (HAVE_DOT)
      set(DOT ${LLVM_PATH_DOT})
    endif()

    if (LLVM_DOXYGEN_EXTERNAL_SEARCH)
      set(enable_searchengine "YES")
      set(searchengine_url "${LLVM_DOXYGEN_SEARCHENGINE_URL}")
      set(enable_server_based_search "YES")
      set(enable_external_search "YES")
      set(extra_search_mappings "${LLVM_DOXYGEN_SEARCH_MAPPINGS}")
    else()
      set(enable_searchengine "NO")
      set(searchengine_url "")
      set(enable_server_based_search "NO")
      set(enable_external_search "NO")
      set(extra_search_mappings "")
    endif()

    # If asked, configure doxygen for the creation of a Qt Compressed Help file.
    if (LLVM_ENABLE_DOXYGEN_QT_HELP)
      set(TSUKI_TOOLS_DOXYGEN_QCH_FILENAME "org.llvm.tsuki.qch" CACHE STRING
        "Filename of the Qt Compressed help file")
      set(TSUKI_TOOLS_DOXYGEN_QHP_NAMESPACE "org.llvm.tsuki" CACHE STRING
        "Namespace under which the intermediate Qt Help Project file lives")
      set(TSUKI_TOOLS_DOXYGEN_QHP_CUST_FILTER_NAME "Tsuki ${TSUKI_VERSION}" CACHE STRING
        "See http://qt-project.org/doc/qt-4.8/qthelpproject.html#custom-filters")
      set(TSUKI_TOOLS_DOXYGEN_QHP_CUST_FILTER_ATTRS "Tsuki,${TSUKI_VERSION}" CACHE STRING
        "See http://qt-project.org/doc/qt-4.8/qthelpproject.html#filter-attributes")
      set(tsuki_tools_doxygen_generate_qhp "YES")
      set(tsuki_tools_doxygen_qch_filename "${TSUKI_DOXYGEN_QCH_FILENAME}")
      set(tsuki_tools_doxygen_qhp_namespace "${TSUKI_DOXYGEN_QHP_NAMESPACE}")
      set(tsuki_tools_doxygen_qhelpgenerator_path "${LLVM_DOXYGEN_QHELPGENERATOR_PATH}")
      set(tsuki_tools_doxygen_qhp_cust_filter_name "${TSUKI_DOXYGEN_QHP_CUST_FILTER_NAME}")
      set(tsuki_tools_doxygen_qhp_cust_filter_attrs "${TSUKI_DOXYGEN_QHP_CUST_FILTER_ATTRS}")
    else()
      set(tsuki_tools_doxygen_generate_qhp "NO")
      set(tsuki_tools_doxygen_qch_filename "")
      set(tsuki_tools_doxygen_qhp_namespace "")
      set(tsuki_tools_doxygen_qhelpgenerator_path "")
      set(tsuki_tools_doxygen_qhp_cust_filter_name "")
      set(tsuki_tools_doxygen_qhp_cust_filter_attrs "")
    endif()

    llvm_configure_doxygen()

    set(abs_top_srcdir)
    set(abs_top_builddir)
    set(DOT)
    set(enable_searchengine)
    set(searchengine_url)
    set(enable_server_based_search)
    set(enable_external_search)
    set(extra_search_mappings)
    set(tsuki_tools_doxygen_generate_qhp)
    set(tsuki_tools_doxygen_qch_filename)
    set(tsuki_tools_doxygen_qhp_namespace)
    set(tsuki_tools_doxygen_qhelpgenerator_path)
    set(tsuki_tools_doxygen_qhp_cust_filter_name)
    set(tsuki_tools_doxygen_qhp_cust_filter_attrs)

    add_custom_target(doxygen-tsuki-tools
      COMMAND ${DOXYGEN_EXECUTABLE} ${CMAKE_CURRENT_BINARY_DIR}/doxygen.cfg
      WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
      COMMENT "Generating tsuki doxygen documentation." VERBATIM)
    set_target_properties(doxygen-tsuki-tools PROPERTIES FOLDER "Tsuki Tools Extra/Docs")

    if (LLVM_BUILD_DOCS)
      add_dependencies(doxygen doxygen-tsuki-tools)
    endif()

    if (NOT LLVM_INSTALL_TOOLCHAIN_ONLY)
      install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/doxygen/html
        DESTINATION docs/html)
    endif()
  endif()
endif()

if (LLVM_ENABLE_SPHINX)
  include(AddSphinxTarget)
  if (SPHINX_FOUND)
    if (${SPHINX_OUTPUT_HTML})
      add_sphinx_target(html tsuki-tools)
    endif()
    if (${SPHINX_OUTPUT_MAN})
      add_sphinx_target(man tsuki-tools)
    endif()
  endif()
endif()
