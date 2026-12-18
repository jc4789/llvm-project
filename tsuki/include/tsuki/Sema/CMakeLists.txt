tsuki_tablegen(AttrTemplateInstantiate.inc -gen-tsuki-attr-template-instantiate
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrTemplateInstantiate)

tsuki_tablegen(AttrParsedAttrKinds.inc -gen-tsuki-attr-parsed-attr-kinds
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrParsedAttrKinds)

tsuki_tablegen(AttrIsTypeDependent.inc -gen-tsuki-attr-is-type-dependent
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrIsTypeDependent)

tsuki_tablegen(AttrSpellingListIndex.inc -gen-tsuki-attr-spelling-index
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrSpellingListIndex)

tsuki_tablegen(AttrParsedAttrImpl.inc -gen-tsuki-attr-parsed-attr-impl
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrParsedAttrImpl)
