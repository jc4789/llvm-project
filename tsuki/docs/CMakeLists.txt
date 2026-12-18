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
    set(TSUKI_DOXYGEN_QCH_FILENAME "org.llvm.tsuki.qch" CACHE STRING
      "Filename of the Qt Compressed help file")
    set(TSUKI_DOXYGEN_QHP_NAMESPACE "org.llvm.tsuki" CACHE STRING
      "Namespace under which the intermediate Qt Help Project file lives")
    set(TSUKI_DOXYGEN_QHP_CUST_FILTER_NAME "Tsuki ${TSUKI_VERSION}" CACHE STRING
      "See http://qt-project.org/doc/qt-4.8/qthelpproject.html#custom-filters")
    set(TSUKI_DOXYGEN_QHP_CUST_FILTER_ATTRS "Tsuki,${TSUKI_VERSION}" CACHE STRING
      "See http://qt-project.org/doc/qt-4.8/qthelpproject.html#filter-attributes")
    set(tsuki_doxygen_generate_qhp "YES")
    set(tsuki_doxygen_qch_filename "${TSUKI_DOXYGEN_QCH_FILENAME}")
    set(tsuki_doxygen_qhp_namespace "${TSUKI_DOXYGEN_QHP_NAMESPACE}")
    set(tsuki_doxygen_qhelpgenerator_path "${LLVM_DOXYGEN_QHELPGENERATOR_PATH}")
    set(tsuki_doxygen_qhp_cust_filter_name "${TSUKI_DOXYGEN_QHP_CUST_FILTER_NAME}")
    set(tsuki_doxygen_qhp_cust_filter_attrs "${TSUKI_DOXYGEN_QHP_CUST_FILTER_ATTRS}")
  else()
    set(tsuki_doxygen_generate_qhp "NO")
    set(tsuki_doxygen_qch_filename "")
    set(tsuki_doxygen_qhp_namespace "")
    set(tsuki_doxygen_qhelpgenerator_path "")
    set(tsuki_doxygen_qhp_cust_filter_name "")
    set(tsuki_doxygen_qhp_cust_filter_attrs "")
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
  set(tsuki_doxygen_generate_qhp)
  set(tsuki_doxygen_qch_filename)
  set(tsuki_doxygen_qhp_namespace)
  set(tsuki_doxygen_qhelpgenerator_path)
  set(tsuki_doxygen_qhp_cust_filter_name)
  set(tsuki_doxygen_qhp_cust_filter_attrs)

  add_custom_target(doxygen-tsuki
    COMMAND ${DOXYGEN_EXECUTABLE} ${CMAKE_CURRENT_BINARY_DIR}/doxygen.cfg
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    COMMENT "Generating tsuki doxygen documentation." VERBATIM)
  set_target_properties(doxygen-tsuki PROPERTIES FOLDER "Tsuki/Docs")

  if (LLVM_BUILD_DOCS)
    add_dependencies(doxygen doxygen-tsuki)
  endif()

  if (NOT LLVM_INSTALL_TOOLCHAIN_ONLY)
    install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/doxygen/html
      DESTINATION docs/html)
  endif()
endif()
endif()

function (gen_rst_file_from_td output_file td_option source docs_targets)
  if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${source}")
    message(FATAL_ERROR "Cannot find source file: ${source} in ${CMAKE_CURRENT_SOURCE_DIR}")
  endif()
  get_filename_component(TABLEGEN_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/${source}" DIRECTORY)
  list(APPEND LLVM_TABLEGEN_FLAGS "-I${TABLEGEN_INCLUDE_DIR}")
  tsuki_tablegen(${output_file} ${td_option} SOURCE ${source} TARGET "gen-${output_file}")
  foreach(target ${docs_targets})
    add_dependencies(${target} gen-${output_file})
  endforeach()
endfunction()

if (LLVM_ENABLE_SPHINX)
  include(AddSphinxTarget)
  if (SPHINX_FOUND AND (${SPHINX_OUTPUT_HTML} OR ${SPHINX_OUTPUT_MAN}))
    # Copy rst files to build directory before generating the html
    # documentation.  Some of the rst files are generated, so they
    # only exist in the build directory.  Sphinx needs all files in
    # the same directory in order to generate the html, so we need to
    # copy all the non-gnerated rst files from the source to the build
    # directory before we run sphinx.
    add_custom_target(copy-tsuki-rst-docs
      COMMAND "${CMAKE_COMMAND}" -E copy_directory
      "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}"

      COMMAND "${CMAKE_COMMAND}" -E copy_if_different
      "${CMAKE_CURRENT_SOURCE_DIR}/../Maintainers.md"
      "${CMAKE_CURRENT_BINARY_DIR}"
    )

    add_custom_command(TARGET copy-tsuki-rst-docs POST_BUILD
      COMMAND "${Python3_EXECUTABLE}"
      ARGS "${CMAKE_CURRENT_BINARY_DIR}/CIR/_raw/PostProcessCIRDocs.py"
           "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}"
      BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/CIR/CIRDialect.md
    )
    if (TSUKI_ENABLE_CIR)
      add_dependencies(copy-tsuki-rst-docs tsuki-cir-doc)
    endif()

    set(docs_targets "")

    if (${SPHINX_OUTPUT_HTML})
      add_sphinx_target(html tsuki SOURCE_DIR "${CMAKE_CURRENT_BINARY_DIR}")

      add_custom_command(TARGET docs-tsuki-html POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy
        "${CMAKE_CURRENT_SOURCE_DIR}/LibASTMatchersReference.html"
        "${CMAKE_CURRENT_BINARY_DIR}/html/LibASTMatchersReference.html")

      list(APPEND docs_targets "docs-tsuki-html")
    endif()
    if (${SPHINX_OUTPUT_MAN})
      add_sphinx_target(man tsuki SOURCE_DIR "${CMAKE_CURRENT_BINARY_DIR}")
      list(APPEND docs_targets "docs-tsuki-man")
    endif()

    # Generated files
    gen_rst_file_from_td(AttributeReference.rst -gen-attr-docs ../include/tsuki/Basic/Attr.td "${docs_targets}")
    gen_rst_file_from_td(DiagnosticsReference.rst -gen-diag-docs ../include/tsuki/Basic/Diagnostic.td "${docs_targets}")
    gen_rst_file_from_td(AMDGPUBuiltinReference.rst -gen-builtin-docs ../include/tsuki/Basic/BuiltinsAMDGPU.td "${docs_targets}")
    gen_rst_file_from_td(TsukiCommandLineReference.rst -gen-opt-docs ../include/tsuki/Options/TsukiOptionDocs.td "${docs_targets}")

    # Another generated file from a different source
    set(docs_tools_dir ${CMAKE_CURRENT_SOURCE_DIR}/tools)
    set(aopts_rst_rel_path analyzer/user-docs/Options.rst)
    set(aopts_rst "${CMAKE_CURRENT_BINARY_DIR}/${aopts_rst_rel_path}")
    set(analyzeroptions_def "${CMAKE_CURRENT_SOURCE_DIR}/../include/tsuki/StaticAnalyzer/Core/AnalyzerOptions.def")
    set(aopts_rst_in "${CMAKE_CURRENT_SOURCE_DIR}/${aopts_rst_rel_path}.in")
    add_custom_command(
      OUTPUT ${aopts_rst}
      COMMAND ${Python3_EXECUTABLE} generate_analyzer_options_docs.py
              --options-def "${analyzeroptions_def}"
              --template "${aopts_rst_in}"
              --out "${aopts_rst}"
      WORKING_DIRECTORY ${docs_tools_dir}
      VERBATIM
      COMMENT "Generating ${aopts_rst}"
      DEPENDS ${docs_tools_dir}/${generate_aopts_docs}
              ${aopts_rst_in}
              copy-tsuki-rst-docs
      )
    add_custom_target(generate-analyzer-options-rst DEPENDS ${aopts_rst})
    foreach(target ${docs_targets})
      add_dependencies(${target} generate-analyzer-options-rst)
    endforeach()

    # Technically this is redundant because generate-analyzer-options-rst
    # depends on the copy operation (because it wants to drop a generated file
    # into a subdirectory of the copied tree), but I'm leaving it here for the
    # sake of clarity.
    foreach(target ${docs_targets})
      add_dependencies(${target} copy-tsuki-rst-docs)
    endforeach()
  endif()
endif()
