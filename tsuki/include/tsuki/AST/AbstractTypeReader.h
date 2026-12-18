//==--- AbstractTypeReader.h - Abstract deserialization for types ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_AST_ABSTRACTTYPEREADER_H
#define LLVM_TSUKI_AST_ABSTRACTTYPEREADER_H

#include "tsuki/AST/AbstractBasicReader.h"
#include "tsuki/AST/DeclObjC.h"
#include "tsuki/AST/Type.h"

namespace tsuki {
namespace serialization {

// template <class PropertyReader>
// class AbstractTypeReader {
// public:
//   AbstractTypeReader(PropertyReader &W);
//   QualType read(Type::TypeClass kind);
// };
//
// The actual class is auto-generated; see TsukiASTPropertiesEmitter.cpp.
#include "tsuki/AST/AbstractTypeReader.inc"

} // end namespace serialization
} // end namespace tsuki

#endif
