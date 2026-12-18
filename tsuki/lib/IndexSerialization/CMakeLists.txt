set(LLVM_LINK_COMPONENTS
  Support
  )

add_tsuki_library(tsukiIndexSerialization
  SerializablePathCollection.cpp

  LINK_LIBS
  tsukiBasic
  )
