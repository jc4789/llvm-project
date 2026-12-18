//===- StmtGraphTraits.h - Graph Traits for the class Stmt ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file defines a template specialization of llvm::GraphTraits to
//  treat ASTs (Stmt*) as graphs
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_AST_STMTGRAPHTRAITS_H
#define LLVM_TSUKI_AST_STMTGRAPHTRAITS_H

#include "tsuki/AST/Stmt.h"
#include "llvm/ADT/DepthFirstIterator.h"
#include "llvm/ADT/GraphTraits.h"

namespace llvm {

template <> struct GraphTraits<tsuki::Stmt *> {
  using NodeRef = tsuki::Stmt *;
  using ChildIteratorType = tsuki::Stmt::child_iterator;
  using nodes_iterator = llvm::df_iterator<tsuki::Stmt *>;

  static NodeRef getEntryNode(tsuki::Stmt *S) { return S; }

  static ChildIteratorType child_begin(NodeRef N) {
    if (N) return N->child_begin();
    else return ChildIteratorType();
  }

  static ChildIteratorType child_end(NodeRef N) {
    if (N) return N->child_end();
    else return ChildIteratorType();
  }

  static nodes_iterator nodes_begin(tsuki::Stmt* S) {
    return df_begin(S);
  }

  static nodes_iterator nodes_end(tsuki::Stmt* S) {
    return df_end(S);
  }
};

template <> struct GraphTraits<const tsuki::Stmt *> {
  using NodeRef = const tsuki::Stmt *;
  using ChildIteratorType = tsuki::Stmt::const_child_iterator;
  using nodes_iterator = llvm::df_iterator<const tsuki::Stmt *>;

  static NodeRef getEntryNode(const tsuki::Stmt *S) { return S; }

  static ChildIteratorType child_begin(NodeRef N) {
    if (N) return N->child_begin();
    else return ChildIteratorType();
  }

  static ChildIteratorType child_end(NodeRef N) {
    if (N) return N->child_end();
    else return ChildIteratorType();
  }

  static nodes_iterator nodes_begin(const tsuki::Stmt* S) {
    return df_begin(S);
  }

  static nodes_iterator nodes_end(const tsuki::Stmt* S) {
    return df_end(S);
  }
};

} // namespace llvm

#endif // LLVM_TSUKI_AST_STMTGRAPHTRAITS_H
