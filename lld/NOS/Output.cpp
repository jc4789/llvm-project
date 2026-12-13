//===- Output.cpp ---------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Output.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/FileOutputBuffer.h"

using namespace llvm;

namespace lld::nos {

bool verifyOutput(ArrayRef<uint8_t> buf, StringRef what) {
  nos_file f;
  nos_fault fault = nos_read(buf.data(), buf.size(), &f);
  if (fault.status == NOS_OK)
    return true;
  error("リンカーの誤り：書いた " + what + " が、読み手（common/nos_read.h）を通らない：" +
        object::describeNOSFault(fault));
  return false;
}

void writeFile(StringRef path, ArrayRef<uint8_t> buf) {
  Expected<std::unique_ptr<FileOutputBuffer>> out =
      FileOutputBuffer::create(path, buf.size());
  if (!out) {
    error(path + "：書けない：" + toString(out.takeError()));
    return;
  }
  std::memcpy((*out)->getBufferStart(), buf.data(), buf.size());
  if (Error e = (*out)->commit())
    error(path + "：書けない：" + toString(std::move(e)));
}

} // namespace lld::nos
