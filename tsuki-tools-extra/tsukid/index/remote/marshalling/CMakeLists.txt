add_tsuki_library(tsukidRemoteMarshalling STATIC
  Marshalling.cpp

  LINK_LIBS
  tsukidRemoteIndexProto
  tsukiDaemon
  tsukidSupport

  DEPENDS
  tsukidRemoteIndexProto

  # Disable PCH, gRPC adds -pthread.
  DISABLE_PCH_REUSE
  )
