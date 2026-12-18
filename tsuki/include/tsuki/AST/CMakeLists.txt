tsuki_tablegen(Attrs.inc -gen-tsuki-attr-classes
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrClasses)

tsuki_tablegen(AttrImpl.inc -gen-tsuki-attr-impl
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrImpl)

tsuki_tablegen(AttrTextNodeDump.inc -gen-tsuki-attr-text-node-dump
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrTextDump)

tsuki_tablegen(AttrNodeTraverse.inc -gen-tsuki-attr-node-traverse
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrTraverse)

tsuki_tablegen(AttrVisitor.inc -gen-tsuki-attr-ast-visitor
  SOURCE ../Basic/Attr.td
  TARGET TsukiAttrVisitor)

tsuki_tablegen(StmtNodes.inc -gen-tsuki-stmt-nodes
  SOURCE ../Basic/StmtNodes.td
  TARGET TsukiStmtNodes)

tsuki_tablegen(DeclNodes.inc -gen-tsuki-decl-nodes
  SOURCE ../Basic/DeclNodes.td
  TARGET TsukiDeclNodes)

tsuki_tablegen(TypeNodes.inc -gen-tsuki-type-nodes
  SOURCE ../Basic/TypeNodes.td
  TARGET TsukiTypeNodes)

tsuki_tablegen(AbstractBasicReader.inc -gen-tsuki-basic-reader
  SOURCE PropertiesBase.td
  TARGET TsukiAbstractBasicReader)

tsuki_tablegen(AbstractBasicWriter.inc -gen-tsuki-basic-writer
  SOURCE PropertiesBase.td
  TARGET TsukiAbstractBasicWriter)

tsuki_tablegen(AbstractTypeReader.inc -gen-tsuki-type-reader
  SOURCE TypeProperties.td
  TARGET TsukiAbstractTypeReader)

tsuki_tablegen(AbstractTypeWriter.inc -gen-tsuki-type-writer
  SOURCE TypeProperties.td
  TARGET TsukiAbstractTypeWriter)

tsuki_tablegen(CommentNodes.inc -gen-tsuki-comment-nodes
  SOURCE ../Basic/CommentNodes.td
  TARGET TsukiCommentNodes)

tsuki_tablegen(CommentHTMLTags.inc -gen-tsuki-comment-html-tags
  SOURCE CommentHTMLTags.td
  TARGET TsukiCommentHTMLTags)

tsuki_tablegen(CommentHTMLTagsProperties.inc -gen-tsuki-comment-html-tags-properties
  SOURCE CommentHTMLTags.td
  TARGET TsukiCommentHTMLTagsProperties)

tsuki_tablegen(CommentHTMLNamedCharacterReferences.inc -gen-tsuki-comment-html-named-character-references
  SOURCE CommentHTMLNamedCharacterReferences.td
  TARGET TsukiCommentHTMLNamedCharacterReferences)

tsuki_tablegen(CommentCommandInfo.inc -gen-tsuki-comment-command-info
  SOURCE CommentCommands.td
  TARGET TsukiCommentCommandInfo)

tsuki_tablegen(CommentCommandList.inc -gen-tsuki-comment-command-list
  SOURCE CommentCommands.td
  TARGET TsukiCommentCommandList)

tsuki_tablegen(StmtDataCollectors.inc -gen-tsuki-data-collectors
  SOURCE StmtDataCollectors.td
  TARGET StmtDataCollectors)
