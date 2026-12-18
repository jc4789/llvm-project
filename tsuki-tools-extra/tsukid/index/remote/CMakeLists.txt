if (TSUKID_ENABLE_REMOTE)
  generate_tsuki_protos_library(tsukidRemoteIndexProto "Index.proto")
  generate_tsuki_protos_library(tsukidMonitoringServiceProto "MonitoringService.proto"
    GRPC)
  generate_tsuki_protos_library(tsukidRemoteIndexServiceProto "Service.proto"
    DEPENDS "Index.proto"
    GRPC)
  # FIXME: Move this into generate_protos. Currently we only mention proto
  # filename as a dependency, but linking requires target name.
  target_link_libraries(tsukidRemoteIndexServiceProto
    PRIVATE
    tsukidRemoteIndexProto
    tsukidMonitoringServiceProto
    )
  include_directories(${CMAKE_CURRENT_BINARY_DIR})

  # FIXME(kirillbobyrev): target_compile_definitions is not working with
  # add_tsuki_library for some reason. Is there any way to make this
  # target-local?
  add_definitions(-DGOOGLE_PROTOBUF_NO_RTTI=1)

  add_tsuki_library(tsukidRemoteIndex STATIC
    Client.cpp

    LINK_LIBS
    tsukidRemoteIndexProto
    tsukidRemoteIndexServiceProto
    tsukidRemoteMarshalling
    tsukiDaemon
    tsukidSupport

    DEPENDS
    tsukidRemoteIndexProto
    tsukidRemoteIndexServiceProto

    # Disable PCH, gRPC adds -pthread.
    DISABLE_PCH_REUSE
    )

  tsuki_target_link_libraries(tsukidRemoteIndex
    PRIVATE
    tsukiBasic
    )

  add_subdirectory(marshalling)
  add_subdirectory(server)
  add_subdirectory(monitor)
else()
  # Provides a no-op implementation of tsukidRemoteIndex.
  add_subdirectory(unimplemented)
endif()
