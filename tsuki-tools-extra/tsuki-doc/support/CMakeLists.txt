# tsuki-doc/support contains support libraries that do not depend
# on tsuki either programmatically or conceptually.
set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_library(tsukiDocSupport STATIC
  File.cpp
  Utils.cpp
  )
