//===- Image.h --------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_NOS_IMAGE_H
#define LLD_NOS_IMAGE_H

namespace lld::nos {

/// 名前を解き、届く塊を決めた後に、イメージ（--kind=program、library、driver、kernel）を書く。
void writeImage();

} // namespace lld::nos

#endif
