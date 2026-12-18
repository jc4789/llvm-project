set(LLVM_LINK_COMPONENTS Support)
list(REMOVE_ITEM LLVM_COMMON_DEPENDS tsuki-tablegen-targets)

add_tsuki_executable(tsuki-tidy-confusable-chars-gen
  BuildConfusableTable.cpp
  )
