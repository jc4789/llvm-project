set(LLVM_LINK_COMPONENTS
  FrontendOpenMP
  Support
  )

add_tsuki_library(tsukiTidyUtils STATIC
  Aliasing.cpp
  ASTUtils.cpp
  BracesAroundStatement.cpp
  DeclRefExprUtils.cpp
  DesignatedInitializers.cpp
  ExceptionAnalyzer.cpp
  ExceptionSpecAnalyzer.cpp
  ExprSequence.cpp
  FileExtensionsUtils.cpp
  FormatStringConverter.cpp
  FixItHintUtils.cpp
  HeaderGuard.cpp
  IncludeInserter.cpp
  IncludeSorter.cpp
  LexerUtils.cpp
  Matchers.cpp
  NamespaceAliaser.cpp
  OptionsUtils.cpp
  RenamerTsukiTidyCheck.cpp
  TransformerTsukiTidyCheck.cpp
  TypeTraits.cpp
  UseRangesCheck.cpp
  UsingInserter.cpp

  LINK_LIBS
  tsukiTidy

  DEPENDS
  omp_gen
  TsukiDriverOptions
  )

tsuki_target_link_libraries(tsukiTidyUtils
  PRIVATE
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiLex
  tsukiSema
  tsukiTooling
  tsukiTransformer
  )
