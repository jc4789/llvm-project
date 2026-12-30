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

// LLVM が int で持つファイルの番号は、n_handle の値そのものである。ハンドルは位置を
// 持たないので、読み書きは位置を渡すか、ファイルの終わりへ足す。
static_assert(sizeof(fs::file_t) == sizeof(n_handle));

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

/// 問いの答えの NFrame を Frame へ取り、中身の先頭の構造体を Record へ写す。
/// 答えた側の構造体に無い欄は 0。Frame は呼び出し側が n_free で返す。
template <typename T>
n_result queryFrame(n_handle H, n_text Name, struct n_schema Schema,
                    struct n_frame *&Frame, T &Record) {
  uint64_t Bytes = 0;
  n_result R = n_handle_query_all(H, Name, &Frame, &Bytes);
  if (R < 0)
    return R;
  if (N_FRAME_READ(Frame, Bytes, Schema, &Record) < 0) {
    n_free(Frame);
    return -N_ERR_CORRUPT;
  }
  return 0;
}

inline n_result queryHandleInfo(n_handle H, StoreEntry &Out) {
  struct n_frame *Frame = nullptr;
  struct n_store_info Info;
  n_result R = queryFrame(H, N_TEXT(N_STORE_QUERY_INFO), N_STORE_INFO_SCHEMA,
                          Frame, Info);
  if (R < 0)
    return R;
  n_text Ty, Nm;
  if (!n_frame_read_text(Frame, Info.type, &Ty) ||
      !n_frame_read_text(Frame, Info.name, &Nm)) {
    n_free(Frame);
    return -N_ERR_CORRUPT;
  }
  Out.VolumeID = Info.volume_id;
  Out.NodeID = Info.node_id;
  Out.Size = Info.size;
  Out.Modified = Info.modified;
  Out.IsFile = (Ty.byte_len == sizeof(N_TYPE_FILE) - 1 &&
                std::memcmp(Ty.utf8_ptr, N_TYPE_FILE,
                            sizeof(N_TYPE_FILE) - 1) == 0);
  Out.Name.assign(reinterpret_cast<const char *>(Nm.utf8_ptr), Nm.byte_len);
  n_free(Frame);
  return 0;
}

inline n_result queryHandleVolume(n_handle H, struct n_store_volume &Out) {
  return N_QUERY_READ(H, N_TEXT(N_STORE_QUERY_VOLUME), N_STORE_VOLUME_SCHEMA,
                      &Out);
}

/// ボリュームの根のパス：そのボリュームのドライブ文字と ":\"。文字が無ければ空。
inline n_result queryRootPath(n_handle H, std::string &Out) {
  struct n_frame *Frame = nullptr;
  struct n_store_volume Volume;
  n_result R = queryFrame(H, N_TEXT(N_STORE_QUERY_VOLUME),
                          N_STORE_VOLUME_SCHEMA, Frame, Volume);
  if (R < 0)
    return R;
  n_text Letter;
  if (!n_frame_read_text(Frame, Volume.letter, &Letter))
    R = -N_ERR_CORRUPT;
  else
    Out.assign(reinterpret_cast<const char *>(Letter.utf8_ptr),
               Letter.byte_len);
  n_free(Frame);
  if (R >= 0 && !Out.empty())
    Out += ":\\";
  return R;
}

/// H の表示の完全なパス。名前の無いファイルと、ドライブ文字の無いボリュームの物は空。
inline n_result queryHandlePath(n_handle H, std::string &Out) {
  struct n_frame *Frame = nullptr;
  struct n_store_path Ans;
  n_result R = queryFrame(H, N_TEXT(N_STORE_QUERY_PATH), N_STORE_PATH_SCHEMA,
                          Frame, Ans);
  if (R < 0)
    return R;
  n_text T;
  if (!n_frame_read_text(Frame, Ans.path, &T)) {
    n_free(Frame);
    return -N_ERR_CORRUPT;
  }
  Out.assign(reinterpret_cast<const char *>(T.utf8_ptr), T.byte_len);
  n_free(Frame);
  if (!Out.empty())
    return 0;
  // ボリュームの根は名前を持たないので、答えのパスが空になる。
  StoreEntry Entry;
  R = queryHandleInfo(H, Entry);
  return R < 0 || Entry.IsFile ? R : queryRootPath(H, Out);
}

/// パスを正規化した完全パス（"C:\a\b"）へ展開する。Result は NUL を持たない。
std::error_code completePath(const Twine &Path, SmallVectorImpl<char> &Result);

/// パスを access の権利と、情報を問う権利（N_ACCESS_QUERY）で開く。ほかの共通の権利
/// （複製、見張り、受け渡し）は、この層が使わないので求めない。下の二つも同じ。
n_result openStorePath(StringRef Path, uint64_t Access, OwnedHandle &Out);

/// パスの親ノードと末尾要素名を開く。
n_result openStoreParent(StringRef Path, uint64_t ParentAccess,
                         OwnedHandle &Parent, std::string &Leaf);

/// parent の下に型 TypeName の子またはファイルを開く／作る。
n_result openStoreChild(n_handle Parent, StringRef Name, uint64_t Access,
                        uint64_t OpenFlags, StringRef TypeName,
                        OwnedHandle &Out);

/// ファイルの中身を Data と原子的に入れ替える。無ければ作る。
std::error_code saveFile(StringRef Path, const void *Data, size_t Bytes);

/// 書いたファイル File を閉じる。名前の無いファイルは、ほかのファイルに入れ替わる中身
/// （N_STORE_REWRITE）で、入れ替わってから戻る。Whole が偽なら、入れ替えずに捨てる。
std::error_code finishFile(n_handle File, bool Whole);

/// Text を、コマンドの出力のチャンネル Output へ送る。Flags は N_COMMAND_TEXT_*。
/// Output が 0（出力の無いプロセス）なら、システムのログへ書く。
std::error_code sendText(n_handle Output, uint64_t Flags, StringRef Text);

} // namespace nocturne
} // namespace sys
} // namespace llvm

#endif
