include_directories(${CMAKE_CURRENT_SOURCE_DIR}/..)

add_tsuki_tool(tsuki-doc
  TsukiDocMain.cpp
  )

tsuki_target_link_libraries(tsuki-doc
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiDocSupport
  tsukiFrontend
  tsukiTooling
  tsukiToolingCore
  )
target_link_libraries(tsuki-doc
  PRIVATE
  tsukiDoc
  )


set(assets
  index.js
  mustache-index.js
  tsuki-doc-default-stylesheet.css
  tsuki-doc-mustache.css
  class-template.mustache
  comment-template.mustache
  enum-template.mustache
  function-template.mustache
  namespace-template.mustache
  template.mustache
  head-template.mustache
  navbar-template.mustache
  index-template.mustache
  alias-template.mustache
  md/all-files-template.mustache
  md/class-template.mustache
  md/comments-partial.mustache
  md/index-template.mustache
  md/namespace-template.mustache
)

set(asset_dir "${CMAKE_CURRENT_SOURCE_DIR}/../assets")
set(resource_dir "${LLVM_RUNTIME_OUTPUT_INTDIR}/../share/tsuki-doc")
set(out_files)

function(copy_files_to_dst src_dir dst_dir file)
  set(src "${src_dir}/${file}")
  set(dst "${dst_dir}/${file}")
  add_custom_command(OUTPUT ${dst}
    DEPENDS ${src}
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${src} ${dst}
    COMMENT "Copying ${file} to ${dst_dir}"
  )
  list(APPEND out_files ${dst})
  set(out_files ${out_files} PARENT_SCOPE)
endfunction(copy_files_to_dst)

foreach(f ${assets})
  install(FILES ${asset_dir}/${f}
    DESTINATION "${CMAKE_INSTALL_DATADIR}/tsuki-doc"
    COMPONENT tsuki-doc)
  copy_files_to_dst(${asset_dir} ${resource_dir} ${f})
endforeach(f)

add_custom_target(copy-tsuki-doc-assets
  DEPENDS ${out_files}
  COMMENT "Copying Tsuki-Doc Assets"
)
set_target_properties(copy-tsuki-doc-assets PROPERTIES FOLDER "Tsuki-Doc/Assets")
add_dependencies(tsuki-doc copy-tsuki-doc-assets)
