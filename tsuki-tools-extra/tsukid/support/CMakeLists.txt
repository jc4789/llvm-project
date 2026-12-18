# tsukid/support contains low-level support libraries that do not depend
# on tsuki either programmatically or conceptually.

set(LLVM_LINK_COMPONENTS
  Support
  )

if(TSUKI_BUILT_STANDALONE)
  # needed to get HAVE_CXX_ATOMICS64_WITHOUT_LIB defined
  include(CheckAtomic)
endif()

set(TSUKID_ATOMIC_LIB "")
if(NOT HAVE_CXX_ATOMICS_WITHOUT_LIB OR NOT HAVE_CXX_ATOMICS64_WITHOUT_LIB)
  list(APPEND TSUKID_ATOMIC_LIB "atomic")
endif()

add_tsuki_library(tsukidSupport STATIC
  Bracket.cpp
  Cancellation.cpp
  Context.cpp
  DirectiveTree.cpp
  FileCache.cpp
  Lex.cpp
  Logger.cpp
  Markup.cpp
  MemoryTree.cpp
  Path.cpp
  Shutdown.cpp
  ThreadCrashReporter.cpp
  Threading.cpp
  ThreadsafeFS.cpp
  Token.cpp
  Trace.cpp

  LINK_LIBS
  ${LLVM_PTHREAD_LIB}
  ${TSUKID_ATOMIC_LIB}
  )

tsuki_target_link_libraries(tsukidSupport
  PRIVATE
  tsukiBasic
  tsukiLex
  )
