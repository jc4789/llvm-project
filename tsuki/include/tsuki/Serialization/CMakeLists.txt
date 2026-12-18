tsuki_tablegen(AttrPCHRead.inc -gen-tsuki-attr-pch-read
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrPCHRead)

tsuki_tablegen(AttrPCHWrite.inc -gen-tsuki-attr-pch-write
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrPCHWrite)
