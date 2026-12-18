//==--- AbstractTypeWriter.h - Abstract serialization for types -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_AST_ABSTRACTTYPEWRITER_H
#define LLVM_TSUKI_AST_ABSTRACTTYPEWRITER_H

#include "tsuki/AST/Type.h"
#include "tsuki/AST/AbstractBasicWriter.h"
#include "tsuki/AST/DeclObjC.h"

namespace tsuki {
namespace serialization {

// template <class PropertyWriter>
// class AbstractTypeWriter {
// public:
//   AbstractTypeWriter(PropertyWriter &W);
//   void write(QualType type);
// };
//
// The actual class is auto-generated; see TsukiASTPropertiesEmitter.cpp.
#include "tsuki/AST/AbstractTypeWriter.inc"

} // end namespace serialization
} // end namespace tsuki

#endif
