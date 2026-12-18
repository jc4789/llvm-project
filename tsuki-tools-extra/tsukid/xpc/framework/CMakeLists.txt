
set(SOURCES
  TsukidXPC.cpp
)
add_tsuki_library(TsukidXPCLib SHARED
  ${SOURCES}
  DEPENDS
  tsukid
)
create_tsukid_xpc_framework(TsukidXPCLib "TsukidXPC")
