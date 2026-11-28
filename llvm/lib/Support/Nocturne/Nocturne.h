//===- llvm/Support/Nocturne/Nocturne.h - Common Nocturne Include File ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The Nocturne implementations of the Support library use Nocturne's native
// interface (nocturne.h): typed handles, documents and folders named by
// complete paths, message channels and apps. This header holds what several
// of them share.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_SUPPORT_NOCTURNE_NOCTURNE_H
#define LLVM_LIB_SUPPORT_NOCTURNE_NOCTURNE_H

#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/FileSystem.h"
#include <cstdint>
#include <nocturne.h>
#include <string>
#include <system_error>

namespace llvm {
namespace sys {
namespace nocturne {

/// A failed n_result is a negated KABI_ERR_* code, which is also the errno value
/// for it, so the generic category names it and compares it with std::errc.
inline std::error_code errorCode(n_result R) {
  return std::error_code(static_cast<int>(-R), std::generic_category());
}

/// Sets *ErrMsg, when there is one, to Prefix and what EC says.
inline void setErrMsg(std::string *ErrMsg, const Twine &Prefix,
                      std::error_code EC) {
  if (ErrMsg)
    *ErrMsg = (Prefix + ": " + EC.message()).str();
}

/// Path as Nocturne takes it: complete ("C:\a\b", with "." and ".." resolved),
/// taken inside this app's folder when it is not complete already. Result is
/// followed by a nul that is not part of it.
std::error_code completePath(const Twine &Path, SmallVectorImpl<char> &Result);

/// The complete path of the program Name names, as find_program finds it: a
/// bare name in the system's folder, then in each app's folder under Programs;
/// any other name completed. Empty when there is none.
std::string findProgram(StringRef Name);

/// A document has no shared cursor, so fs keeps where each handle reads and
/// writes next: from the start of a document fs opened, and at the end of one
/// it opened to append to. A document the app was given (its input or output)
/// is read from its start and written at its end, as another app reads that
/// output after it. A channel carries the bytes in order, as messages.
///
/// Reading is fs::readNativeFile. write writes all of Data where H writes.
std::error_code write(fs::file_t H, StringRef Data);

/// Where H reads and writes next in a document, or -1 when H has no such
/// place: it appends, or it is a channel.
int64_t position(fs::file_t H);
std::error_code setPosition(fs::file_t H, uint64_t Position);

/// Closes H, which saves a document it replaces, and forgets what fs kept
/// for it.
std::error_code close(fs::file_t H);

} // namespace nocturne
} // namespace sys
} // namespace llvm

#endif
