//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_TSUKITIDYPROFILING_H
#define LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_TSUKITIDYPROFILING_H

#include "llvm/ADT/StringMap.h"
#include "llvm/Support/Chrono.h"
#include "llvm/Support/Timer.h"
#include <optional>
#include <string>

namespace llvm {
class raw_ostream;
} // namespace llvm

namespace tsuki::tidy {

class TsukiTidyProfiling {
public:
  struct StorageParams {
    llvm::sys::TimePoint<> Timestamp;
    std::string SourceFilename;
    std::string StoreFilename;

    StorageParams() = default;

    StorageParams(llvm::StringRef ProfilePrefix, llvm::StringRef SourceFile);
  };

private:
  std::optional<StorageParams> Storage;

  void printUserFriendlyTable(llvm::raw_ostream &OS, llvm::TimerGroup &TG);
  void printAsJSON(llvm::raw_ostream &OS, llvm::TimerGroup &TG);
  void storeProfileData(llvm::TimerGroup &TG);

public:
  llvm::StringMap<llvm::TimeRecord> Records;

  TsukiTidyProfiling() = default;

  TsukiTidyProfiling(std::optional<StorageParams> Storage);

  ~TsukiTidyProfiling();
};

} // namespace tsuki::tidy

#endif // LLVM_TSUKI_TOOLS_EXTRA_TSUKI_TIDY_TSUKITIDYPROFILING_H
