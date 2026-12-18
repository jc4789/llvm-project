add_tsuki_library(tsukiIncludeFixerPlugin STATIC
  IncludeFixerPlugin.cpp

  LINK_LIBS
  tsukiAST
  tsukiBasic
  tsukiFrontend
  tsukiIncludeFixer
  tsukiParse
  tsukiSema
  tsukiTooling
  ${LLVM_PTHREAD_LIB}

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )
