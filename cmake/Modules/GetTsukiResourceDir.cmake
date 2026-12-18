# get tsuki resource directory
#
# usage:
#  get_tsuki_resource_dir(out_var [PREFIX prefix] [SUBDIR subdirectory])
#
# user can use `PREFIX` to prepend some path to it or use `SUBDIR` to
# get subdirectory under tsuki resource dir

function(get_tsuki_resource_dir out_var)
  cmake_parse_arguments(ARG "" "PREFIX;SUBDIR" "" ${ARGN})

  if(DEFINED TSUKI_RESOURCE_DIR AND NOT TSUKI_RESOURCE_DIR STREQUAL "")
    set(ret_dir bin)
    cmake_path(APPEND ret_dir ${TSUKI_RESOURCE_DIR})
  else()
    if (NOT TSUKI_VERSION_MAJOR)
      string(REGEX MATCH "^[0-9]+" TSUKI_VERSION_MAJOR ${PACKAGE_VERSION})
    endif()
    set(ret_dir lib${LLVM_LIBDIR_SUFFIX}/tsuki/${TSUKI_VERSION_MAJOR})
  endif()

  if(ARG_PREFIX)
    set(ret_dir ${ARG_PREFIX}/${ret_dir})
  endif()
  if(ARG_SUBDIR)
    set(ret_dir ${ret_dir}/${ARG_SUBDIR})
  endif()

  set(${out_var} ${ret_dir} PARENT_SCOPE)
endfunction()
