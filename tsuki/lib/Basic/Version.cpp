//===- Version.cpp - Tsuki Version Number -----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file defines several version-related utility functions for Tsuki.
//
//===----------------------------------------------------------------------===//

#include "tsuki/Basic/Version.h"
#include "tsuki/Basic/LLVM.h"
#include "tsuki/Config/config.h"
#include "llvm/Support/raw_ostream.h"
#include <cstdlib>
#include <cstring>

#include "VCSVersion.inc"

namespace tsuki {

std::string getTsukiRepositoryPath() {
#if defined(TSUKI_REPOSITORY_STRING)
  return TSUKI_REPOSITORY_STRING;
#else
#ifdef TSUKI_REPOSITORY
  return TSUKI_REPOSITORY;
#else
  return "";
#endif
#endif
}

std::string getLLVMRepositoryPath() {
#ifdef LLVM_REPOSITORY
  return LLVM_REPOSITORY;
#else
  return "";
#endif
}

std::string getTsukiRevision() {
#ifdef TSUKI_REVISION
  return TSUKI_REVISION;
#else
  return "";
#endif
}

std::string getLLVMRevision() {
#ifdef LLVM_REVISION
  return LLVM_REVISION;
#else
  return "";
#endif
}

std::string getTsukiVendor() {
#ifdef TSUKI_VENDOR
  return TSUKI_VENDOR;
#else
  return "";
#endif
}

std::string getTsukiFullRepositoryVersion() {
  std::string buf;
  llvm::raw_string_ostream OS(buf);
  std::string Path = getTsukiRepositoryPath();
  std::string Revision = getTsukiRevision();
  if (!Path.empty() || !Revision.empty()) {
    OS << '(';
    if (!Path.empty())
      OS << Path;
    if (!Revision.empty()) {
      if (!Path.empty())
        OS << ' ';
      OS << Revision;
    }
    OS << ')';
  }
  // Support LLVM in a separate repository.
  std::string LLVMRev = getLLVMRevision();
  if (!LLVMRev.empty() && LLVMRev != Revision) {
    OS << " (";
    std::string LLVMRepo = getLLVMRepositoryPath();
    if (!LLVMRepo.empty())
      OS << LLVMRepo << ' ';
    OS << LLVMRev << ')';
  }
  return buf;
}

std::string getTsukiFullVersion() {
  return getTsukiToolFullVersion("tsuki");
}

std::string getTsukiToolFullVersion(StringRef ToolName) {
  std::string buf;
  llvm::raw_string_ostream OS(buf);
  OS << getTsukiVendor() << ToolName << " version " TSUKI_VERSION_STRING;

  std::string repo = getTsukiFullRepositoryVersion();
  if (!repo.empty()) {
    OS << " " << repo;
  }

  return buf;
}

std::string getTsukiFullCPPVersion() {
  // The version string we report in __VERSION__ is just a compacted version of
  // the one we report on the command line.
  std::string buf;
  llvm::raw_string_ostream OS(buf);
  OS << getTsukiVendor() << "Tsuki " TSUKI_VERSION_STRING;

  std::string repo = getTsukiFullRepositoryVersion();
  if (!repo.empty()) {
    OS << " " << repo;
  }

  return buf;
}

} // end namespace tsuki
