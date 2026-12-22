//===- llvm/Support/Nocturne/Nocturne.h - Common Nocturne Include File ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Support の Nocturne 実装は現行 64 bit ネイティブ ABI（core.NLIB：<nocturne/core.h>）
// の上に直接構築する。型付きノードとファイル、NFrame、非同期 I/O、64 bit ハンドルを用い、
// POSIX・テレタイプ・ANSI エスケープ・環境変数に依存しない。
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_SUPPORT_NOCTURNE_NOCTURNE_H
#define LLVM_LIB_SUPPORT_NOCTURNE_NOCTURNE_H

#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/FileSystem.h"
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <nocturne/core.h>
#include <string>
#include <system_error>
#include <uchar.h>
#include <vector>

namespace llvm {
namespace sys {
namespace nocturne {

/// 失敗した n_result（負の N_ERR_*）を std::error_code へ写像する。
inline std::error_code errorCode(n_result R) {
  if (R >= 0)
    return std::error_code();
  switch (-R) {
  case N_ERR_NOT_FOUND:
    return make_error_code(std::errc::no_such_file_or_directory);
  case N_ERR_EXISTS:
    return make_error_code(std::errc::file_exists);
  case N_ERR_DENIED:
    return make_error_code(std::errc::permission_denied);
  case N_ERR_NO_MEMORY:
    return make_error_code(std::errc::not_enough_memory);
  case N_ERR_INVALID:
    return make_error_code(std::errc::invalid_argument);
  case N_ERR_WRONG_TYPE:
    return make_error_code(std::errc::not_a_directory);
  case N_ERR_NO_HANDLE:
    return make_error_code(std::errc::bad_file_descriptor);
  case N_ERR_BUSY:
    return make_error_code(std::errc::device_or_resource_busy);
  case N_ERR_NOT_READY:
    return make_error_code(std::errc::resource_unavailable_try_again);
  case N_ERR_CLOSED:
    return make_error_code(std::errc::broken_pipe);
  case N_ERR_TIMEOUT:
    return make_error_code(std::errc::timed_out);
  case N_ERR_CANCELLED:
    return make_error_code(std::errc::operation_canceled);
  case N_ERR_TOO_LARGE:
    return make_error_code(std::errc::value_too_large);
  case N_ERR_NOT_EMPTY:
    return make_error_code(std::errc::directory_not_empty);
  case N_ERR_IO:
    return make_error_code(std::errc::io_error);
  case N_ERR_UNSUPPORTED:
    return make_error_code(std::errc::function_not_supported);
  case N_ERR_BAD_ADDRESS:
    return make_error_code(std::errc::bad_address);
  case N_ERR_NO_SPACE:
    return make_error_code(std::errc::no_space_on_device);
  case N_ERR_CORRUPT:
    return make_error_code(std::errc::illegal_byte_sequence);
  default:
    return make_error_code(std::errc::io_error);
  }
}

/// 結果コードの説明文。
inline std::string resultText(n_result R) { return errorCode(R).message(); }

/// ErrMsg があれば、Prefix と EC の文を書く。
inline void setErrMsg(std::string *ErrMsg, const Twine &Prefix,
                      std::error_code EC) {
  if (ErrMsg)
    *ErrMsg = (Prefix + ": " + EC.message()).str();
}

inline n_text textOf(StringRef S) {
  return n_text{reinterpret_cast<const uint8_t *>(S.data()), S.size()};
}

/// 64 bit ハンドルの RAII 所有者。owned=false は起動フレーム等からの借り物。
struct OwnedHandle {
  n_handle H = 0;
  bool Owned = false;

  OwnedHandle() = default;
  OwnedHandle(n_handle Handle, bool Take) : H(Handle), Owned(Take) {}
  OwnedHandle(const OwnedHandle &) = delete;
  OwnedHandle &operator=(const OwnedHandle &) = delete;
  OwnedHandle(OwnedHandle &&O) noexcept : H(O.H), Owned(O.Owned) {
    O.H = 0;
    O.Owned = false;
  }
  OwnedHandle &operator=(OwnedHandle &&O) noexcept {
    if (this != &O) {
      close();
      H = O.H;
      Owned = O.Owned;
      O.H = 0;
      O.Owned = false;
    }
    return *this;
  }
  ~OwnedHandle() { close(); }

  void reset(n_handle Handle = 0, bool Take = false) {
    close();
    H = Handle;
    Owned = Take;
  }

  n_handle release() {
    n_handle R = H;
    H = 0;
    Owned = false;
    return R;
  }

  n_result close() {
    n_result R = (H != 0 && Owned) ? n_handle_close(H) : 0;
    H = 0;
    Owned = false;
    return R;
  }
};

struct StoreEntry {
  uint64_t VolumeID = 0;
  uint64_t NodeID = 0;
  uint64_t Size = 0;
  int64_t Modified = 0; // 壁時計の ns（core/time.h）
  bool IsFile = false;
  std::string Name;
};

/// 一回の読み書き。動いた byte の数で、頼んだ数より少ないことがあり、読みは
/// 終わりで 0。
inline n_result storeRead(n_handle H, uint64_t Offset, void *Buffer,
                          uint64_t Bytes) {
  struct n_store_read Args = {Offset, Buffer, Bytes};
  return n_handle_call_wait(H, N_STORE_READ, &Args, sizeof(Args), nullptr);
}
inline n_result storeWrite(n_handle H, uint64_t Offset, const void *Data,
                           uint64_t Bytes) {
  struct n_store_write Args = {Offset, Data, Bytes};
  return n_handle_call_wait(H, N_STORE_WRITE, &Args, sizeof(Args), nullptr);
}

/// 問いの答えの NFrame を取得する。呼び出し側が n_free で返す。
inline n_result queryFrame(n_handle H, n_text Name, struct n_schema Schema,
                           uint64_t MinPayload, struct n_frame **Out,
                           uint64_t *OutBytes = nullptr) {
  uint64_t Bytes = sizeof(struct n_frame) + MinPayload + 256;
  for (;;) {
    void *Mem = nullptr;
    n_result R = n_alloc(Bytes, 0, &Mem);
    if (R < 0)
      return R;
    auto *Frame = static_cast<struct n_frame *>(Mem);
    R = n_handle_query(H, Name, Frame, Bytes);
    if (R >= 0 && static_cast<uint64_t>(R) > Bytes) {
      n_free(Frame);
      Bytes = static_cast<uint64_t>(R);
      continue;
    }
    if (R < 0 || !n_frame_fits(Frame, Bytes) || !n_frame_is(Frame, Schema) ||
        Frame->payload_bytes < MinPayload) {
      n_free(Frame);
      return R < 0 ? R : -N_ERR_CORRUPT;
    }
    *Out = Frame;
    if (OutBytes)
      *OutBytes = Bytes;
    return 0;
  }
}

inline n_result queryHandlePath(n_handle H, std::string &Out) {
  struct n_frame *Frame = nullptr;
  n_result R = queryFrame(H, N_TEXT(N_STORE_QUERY_PATH), N_STORE_PATH_SCHEMA,
                          sizeof(struct n_store_path), &Frame);
  if (R < 0)
    return R;
  const auto *Ans =
      static_cast<const struct n_store_path *>(n_frame_payload(Frame));
  if (!n_frame_slice_fits(Frame, Ans->path, 1)) {
    n_free(Frame);
    return -N_ERR_CORRUPT;
  }
  n_text T = n_frame_text(Frame, Ans->path);
  Out.assign(reinterpret_cast<const char *>(T.utf8_ptr), T.byte_len);
  n_free(Frame);
  return 0;
}

inline n_result queryHandleInfo(n_handle H, StoreEntry &Out) {
  struct n_frame *Frame = nullptr;
  n_result R = queryFrame(H, N_TEXT(N_STORE_QUERY_INFO), N_STORE_INFO_SCHEMA,
                          sizeof(struct n_store_info), &Frame);
  if (R < 0)
    return R;
  const auto *Info =
      static_cast<const struct n_store_info *>(n_frame_payload(Frame));
  if (!n_frame_slice_fits(Frame, Info->type, 1) ||
      !n_frame_slice_fits(Frame, Info->name, 1)) {
    n_free(Frame);
    return -N_ERR_CORRUPT;
  }
  n_text Ty = n_frame_text(Frame, Info->type);
  n_text Nm = n_frame_text(Frame, Info->name);
  Out.VolumeID = Info->volume_id;
  Out.NodeID = Info->node_id;
  Out.Size = Info->size;
  Out.Modified = Info->modified;
  Out.IsFile = (Ty.byte_len == sizeof(N_TYPE_FILE) - 1 &&
                std::memcmp(Ty.utf8_ptr, N_TYPE_FILE,
                            sizeof(N_TYPE_FILE) - 1) == 0);
  Out.Name.assign(reinterpret_cast<const char *>(Nm.utf8_ptr), Nm.byte_len);
  n_free(Frame);
  return 0;
}

inline n_result queryHandleVolume(n_handle H, struct n_store_volume &Out) {
  struct n_frame *Frame = nullptr;
  n_result R =
      queryFrame(H, N_TEXT(N_STORE_QUERY_VOLUME), N_STORE_VOLUME_SCHEMA,
                 sizeof(struct n_store_volume), &Frame);
  if (R < 0)
    return R;
  std::memcpy(&Out, n_frame_payload(Frame), sizeof(Out));
  n_free(Frame);
  return 0;
}

/// パスを正規化した完全パス（"C:\a\b"）へ展開する。Result は NUL を持たない。
std::error_code completePath(const Twine &Path, SmallVectorImpl<char> &Result);

/// パスを access の権利で開く。
n_result openStorePath(StringRef Path, uint64_t Access, OwnedHandle &Out);

/// パスの親ノードと末尾要素名を開く。
n_result openStoreParent(StringRef Path, uint64_t ParentAccess,
                         OwnedHandle &Parent, std::string &Leaf);

/// parent の下に型 TypeName の子またはファイルを開く／作る。
n_result openStoreChild(n_handle Parent, StringRef Name, uint64_t Access,
                        uint64_t OpenFlags, StringRef TypeName,
                        OwnedHandle &Out);

/// ファイルを原子的に書き出す（既存があれば N_STORE_REWRITE で置換）。
std::error_code saveFile(StringRef Path, const void *Data, size_t Bytes);

/// 標準出力/ログ・開いたファイルへの書き込み。
std::error_code write(fs::file_t H, StringRef Data);

/// ファイルの現在位置。非シーク対象は -1。
int64_t position(fs::file_t H);
std::error_code setPosition(fs::file_t H, uint64_t Position);

/// ローカル FD を閉じる。
std::error_code close(fs::file_t H);

} // namespace nocturne
} // namespace sys
} // namespace llvm

#endif
