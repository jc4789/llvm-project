tsuki_tablegen(Nodes.inc -gen-tsuki-syntax-node-list
  SOURCE Nodes.td
  TARGET TsukiSyntaxNodeList)

tsuki_tablegen(NodeClasses.inc -gen-tsuki-syntax-node-classes
  SOURCE Nodes.td
  TARGET TsukiSyntaxNodeClasses)
