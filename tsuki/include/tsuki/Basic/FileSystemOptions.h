//===--- FileSystemOptions.h - File System Options --------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Defines the tsuki::FileSystemOptions interface.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_BASIC_FILESYSTEMOPTIONS_H
#define LLVM_TSUKI_BASIC_FILESYSTEMOPTIONS_H

#include <string>

namespace tsuki {

/// Keeps track of options that affect how file operations are performed.
class FileSystemOptions {
public:
  /// If set, paths are resolved as if the working directory was
  /// set to the value of WorkingDir.
  std::string WorkingDir;
};

} // end namespace tsuki

#endif
