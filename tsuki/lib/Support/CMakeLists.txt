set(LLVM_COMMON_DEPENDS_OLD ${LLVM_COMMON_DEPENDS})

# Drop tsuki-tablegen-targets from LLVM_COMMON_DEPENDS.
# so that we could use tsukiSupport within tsuki-tblgen and other tsuki
# component.
list(REMOVE_ITEM LLVM_COMMON_DEPENDS tsuki-tablegen-targets)

set(LLVM_LINK_COMPONENTS
  Support
  )

set(tsukiSupport_sources
  RISCVVIntrinsicUtils.cpp
  )

add_tsuki_library(tsukiSupport ${tsukiSupport_sources})

if (TARGET obj.tsukiSupport)
  add_library(tsukiSupport_tablegen ALIAS obj.tsukiSupport)
elseif (NOT LLVM_LINK_LLVM_DYLIB)
  add_library(tsukiSupport_tablegen ALIAS tsukiSupport)
else()
  # Build a version of the support library that does not link against
  # libLLVM-*.so, to be used by tsuki-tblgen. This is so tsuki-tblgen doesn't
  # link against libLLVMSupport twice (once statically and once via
  # libLLVM-*.so).
  add_llvm_library(tsukiSupport_tablegen
    BUILDTREE_ONLY STATIC DISABLE_LLVM_LINK_LLVM_DYLIB
    ${tsukiSupport_sources})
endif()

set(LLVM_COMMON_DEPENDS ${LLVM_COMMON_DEPENDS_OLD})
