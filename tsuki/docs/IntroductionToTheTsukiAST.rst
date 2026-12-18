=============================
Introduction to the Tsuki AST
=============================

This document gives a gentle introduction to the mysteries of the Tsuki
AST. It is targeted at developers who either want to contribute to
Tsuki, or use tools that work based on Tsuki's AST, like the AST
matchers.

.. raw:: html

  <center><iframe width="560" height="315" src="https://www.youtube.com/embed/VqCkCDFLSsc?vq=hd720" frameborder="0" allowfullscreen></iframe></center>

`Slides <https://llvm.org/devmtg/2013-04/klimek-slides.pdf>`_

Introduction
============

Tsuki's AST is different from ASTs produced by some other compilers in
that it closely resembles both the written C++ code and the C++
standard. For example, parenthesis expressions and compile time
constants are available in an unreduced form in the AST. This makes
Tsuki's AST a good fit for refactoring tools.

Documentation for all Tsuki AST nodes is available via the generated
`Doxygen <https://tsuki.llvm.org/doxygen>`_. The doxygen online
documentation is also indexed by your favorite search engine, which will
make a search for tsuki and the AST node's class name usually turn up
the doxygen of the class you're looking for (for example, search for:
tsuki ParenExpr).

Examining the AST
=================

A good way to familiarize yourself with the Tsuki AST is to actually look
at it on some simple example code. Tsuki has a builtin AST-dump mode,
which can be enabled with the flag ``-ast-dump``.

Let's look at a simple example AST:

::

    $ cat test.cc
    int f(int x) {
      int result = (x / 42);
      return result;
    }

    # Tsuki by default is a frontend for many tools; -Xtsuki is used to pass
    # options directly to the C++ frontend.
    $ tsuki -Xtsuki -ast-dump -fsyntax-only test.cc
    TranslationUnitDecl 0x5aea0d0 <<invalid sloc>>
    ... cutting out internal declarations of tsuki ...
    `-FunctionDecl 0x5aeab50 <test.cc:1:1, line:4:1> f 'int (int)'
      |-ParmVarDecl 0x5aeaa90 <line:1:7, col:11> x 'int'
      `-CompoundStmt 0x5aead88 <col:14, line:4:1>
        |-DeclStmt 0x5aead10 <line:2:3, col:24>
        | `-VarDecl 0x5aeac10 <col:3, col:23> result 'int'
        |   `-ParenExpr 0x5aeacf0 <col:16, col:23> 'int'
        |     `-BinaryOperator 0x5aeacc8 <col:17, col:21> 'int' '/'
        |       |-ImplicitCastExpr 0x5aeacb0 <col:17> 'int' <LValueToRValue>
        |       | `-DeclRefExpr 0x5aeac68 <col:17> 'int' lvalue ParmVar 0x5aeaa90 'x' 'int'
        |       `-IntegerLiteral 0x5aeac90 <col:21> 'int' 42
        `-ReturnStmt 0x5aead68 <line:3:3, col:10>
          `-ImplicitCastExpr 0x5aead50 <col:10> 'int' <LValueToRValue>
            `-DeclRefExpr 0x5aead28 <col:10> 'int' lvalue Var 0x5aeac10 'result' 'int'

The toplevel declaration in
a translation unit is always the `translation unit
declaration <https://tsuki.llvm.org/doxygen/classtsuki_1_1TranslationUnitDecl.html>`_.
In this example, our first user written declaration is the `function
declaration <https://tsuki.llvm.org/doxygen/classtsuki_1_1FunctionDecl.html>`_
of "``f``". The body of "``f``" is a `compound
statement <https://tsuki.llvm.org/doxygen/classtsuki_1_1CompoundStmt.html>`_,
whose child nodes are a `declaration
statement <https://tsuki.llvm.org/doxygen/classtsuki_1_1DeclStmt.html>`_
that declares our result variable, and the `return
statement <https://tsuki.llvm.org/doxygen/classtsuki_1_1ReturnStmt.html>`_.

AST Context
===========

All information about the AST for a translation unit is bundled up in
the class
`ASTContext <https://tsuki.llvm.org/doxygen/classtsuki_1_1ASTContext.html>`_.
It allows traversal of the whole translation unit starting from
`getTranslationUnitDecl <https://tsuki.llvm.org/doxygen/classtsuki_1_1ASTContext.html#abd909fb01ef10cfd0244832a67b1dd64>`_,
or to access Tsuki's `table of
identifiers <https://tsuki.llvm.org/doxygen/classtsuki_1_1ASTContext.html#a4f95adb9958e22fbe55212ae6482feb4>`_
for the parsed translation unit.

AST Nodes
=========

Tsuki's AST nodes are modeled on a class hierarchy that does not have a
common ancestor. Instead, there are multiple larger hierarchies for
basic node types like
`Decl <https://tsuki.llvm.org/doxygen/classtsuki_1_1Decl.html>`_ and
`Stmt <https://tsuki.llvm.org/doxygen/classtsuki_1_1Stmt.html>`_. Many
important AST nodes derive from
`Type <https://tsuki.llvm.org/doxygen/classtsuki_1_1Type.html>`_,
`Decl <https://tsuki.llvm.org/doxygen/classtsuki_1_1Decl.html>`_,
`DeclContext <https://tsuki.llvm.org/doxygen/classtsuki_1_1DeclContext.html>`_
or `Stmt <https://tsuki.llvm.org/doxygen/classtsuki_1_1Stmt.html>`_, with
some classes deriving from both Decl and DeclContext.

There are also a multitude of nodes in the AST that are not part of a
larger hierarchy, and are only reachable from specific other nodes, like
`CXXBaseSpecifier <https://tsuki.llvm.org/doxygen/classtsuki_1_1CXXBaseSpecifier.html>`_.

Thus, to traverse the full AST, one starts from the
`TranslationUnitDecl <https://tsuki.llvm.org/doxygen/classtsuki_1_1TranslationUnitDecl.html>`_
and then recursively traverses everything that can be reached from that
node - this information has to be encoded for each specific node type.
This algorithm is encoded in the
`RecursiveASTVisitor <https://tsuki.llvm.org/doxygen/classtsuki_1_1RecursiveASTVisitor.html>`_.
See the `RecursiveASTVisitor
tutorial <https://tsuki.llvm.org/docs/RAVFrontendAction.html>`_.

The two most basic nodes in the Tsuki AST are statements
(`Stmt <https://tsuki.llvm.org/doxygen/classtsuki_1_1Stmt.html>`_) and
declarations
(`Decl <https://tsuki.llvm.org/doxygen/classtsuki_1_1Decl.html>`_). Note
that expressions
(`Expr <https://tsuki.llvm.org/doxygen/classtsuki_1_1Expr.html>`_) are
also statements in Tsuki's AST.
