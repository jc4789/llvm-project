set(LLVM_LINK_COMPONENTS Support)

add_tsuki_library(tsukiToolingRefactoring
  ASTSelection.cpp
  ASTSelectionRequirements.cpp
  AtomicChange.cpp
  Extract/Extract.cpp
  Extract/SourceExtraction.cpp
  Lookup.cpp
  RefactoringActions.cpp
  Rename/RenamingAction.cpp
  Rename/SymbolOccurrences.cpp
  Rename/USRFinder.cpp
  Rename/USRFindingAction.cpp
  Rename/USRLocFinder.cpp

  LINK_LIBS
  tsukiAST
  tsukiASTMatchers
  tsukiBasic
  tsukiFormat
  tsukiLex
  tsukiRewrite
  tsukiToolingCore
  tsukiUnifiedSymbolResolution

  DEPENDS
  omp_gen
  )
