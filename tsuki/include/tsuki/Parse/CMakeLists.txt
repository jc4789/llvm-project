tsuki_tablegen(AttrParserStringSwitches.inc -gen-tsuki-attr-parser-string-switches
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrParserStringSwitches)

tsuki_tablegen(AttrSubMatchRulesParserStringSwitches.inc
  -gen-tsuki-attr-subject-match-rules-parser-string-switches
  EXTRA_INCLUDES ${CMAKE_CURRENT_SOURCE_DIR}/../../
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrSubMatchRulesParserStringSwitches)
