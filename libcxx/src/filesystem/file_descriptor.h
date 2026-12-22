//===----------------------------------------------------------------------===////
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-FileCopyrightText: Nocturne contributors
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===////

#ifndef FILESYSTEM_FILE_DESCRIPTOR_H
#define FILESYSTEM_FILE_DESCRIPTOR_H

#include <__config>
#include <cstdint>
#include <filesystem>
#include <string_view>
#include <system_error>
#include <utility>

#include "error.h"
#include "posix_compat.h"
#include "time_utils.h"

#if defined(_LIBCPP_WIN32API)
#  define WIN32_LEAN_AND_MEAN
#  define NOMINMAX
#  include <windows.h>
#elif defined(__nocturne__)
#  include <cstring>
#  include <cwctype>
extern "C" {
#  include <nocturne/core/frame.h>
}
#  include <nocturne/core.h>
#  include <string>
#  include <uchar.h>
#  include <vector>
#else
#  include <dirent.h> // for DIR & friends
#  include <fcntl.h>  // values for fchmodat
#  include <sys/stat.h>
#  include <sys/statvfs.h>
#  include <unistd.h>
#endif // defined(_LIBCPP_WIN32API)

_LIBCPP_BEGIN_NAMESPACE_FILESYSTEM

namespace detail {

#if defined(__nocturne__)

// Nocturne のストアは型付きノードとファイル（core/store.h）から成る。
// パスはプロセスが持つノードのハンドルの中で解き、操作は n_handle_open・n_handle_query・
// n_handle_call・n_handle_call_wait で行う。リンク、装置、所有者、POSIX 権利 bit は無い。

inline error_code native_error(n_result r) {
  if (r >= 0)
    return error_code{};
  switch (-r) {
  case N_ERR_NOT_FOUND:
    return make_error_code(errc::no_such_file_or_directory);
  case N_ERR_EXISTS:
    return make_error_code(errc::file_exists);
  case N_ERR_DENIED:
    return make_error_code(errc::permission_denied);
  case N_ERR_NO_MEMORY:
    return make_error_code(errc::not_enough_memory);
  case N_ERR_INVALID:
    return make_error_code(errc::invalid_argument);
  case N_ERR_WRONG_TYPE:
    return make_error_code(errc::not_a_directory);
  case N_ERR_NO_HANDLE:
    return make_error_code(errc::bad_file_descriptor);
  case N_ERR_BUSY:
    return make_error_code(errc::device_or_resource_busy);
  case N_ERR_NOT_READY:
    return make_error_code(errc::resource_unavailable_try_again);
  case N_ERR_CLOSED:
    return make_error_code(errc::broken_pipe);
  case N_ERR_TIMEOUT:
    return make_error_code(errc::timed_out);
  case N_ERR_CANCELLED:
    return make_error_code(errc::operation_canceled);
  case N_ERR_TOO_LARGE:
    return make_error_code(errc::value_too_large);
  case N_ERR_NOT_EMPTY:
    return make_error_code(errc::directory_not_empty);
  case N_ERR_IO:
    return make_error_code(errc::io_error);
  case N_ERR_UNSUPPORTED:
    return make_error_code(errc::function_not_supported);
  case N_ERR_BAD_ADDRESS:
    return make_error_code(errc::bad_address);
  case N_ERR_NO_SPACE:
    return make_error_code(errc::no_space_on_device);
  case N_ERR_CORRUPT:
    return make_error_code(errc::illegal_byte_sequence);
  default:
    return make_error_code(errc::io_error);
  }
}

struct StoreEntry {
  uint64_t volume_id = 0;
  uint64_t node_id   = 0;
  uint64_t size      = 0;
  int64_t modified   = 0; // 壁時計の ns（core/time.h）
  bool is_file       = false;
  string name;
};

struct OwnedHandle {
  n_handle h = 0;
  bool owned = false;

  OwnedHandle() = default;
  OwnedHandle(n_handle handle, bool take) : h(handle), owned(take) {}
  OwnedHandle(const OwnedHandle&)            = delete;
  OwnedHandle& operator=(const OwnedHandle&) = delete;
  OwnedHandle(OwnedHandle&& o) noexcept : h(o.h), owned(o.owned) {
    o.h     = 0;
    o.owned = false;
  }
  OwnedHandle& operator=(OwnedHandle&& o) noexcept {
    if (this != &o) {
      close();
      h       = o.h;
      owned   = o.owned;
      o.h     = 0;
      o.owned = false;
    }
    return *this;
  }
  ~OwnedHandle() { close(); }

  void reset(n_handle handle = 0, bool take = false) {
    close();
    h     = handle;
    owned = take;
  }

  n_result close() {
    n_result r = (h != 0 && owned) ? n_handle_close(h) : 0;
    h          = 0;
    owned      = false;
    return r;
  }
};

inline n_text text_of(string_view s) {
  return n_text{reinterpret_cast<const uint8_t*>(s.data()), s.size()};
}

// 一回の読み書き。動いた byte の数で、頼んだ数より少ないことがあり、読みは終わりで 0。
inline n_result store_read(n_handle h, uint64_t offset, void* buffer, uint64_t bytes) {
  struct n_store_read args = {offset, buffer, bytes};
  return n_handle_call_wait(h, N_STORE_READ, &args, sizeof(args), nullptr);
}

inline n_result store_write(n_handle h, uint64_t offset, const void* data, uint64_t bytes) {
  struct n_store_write args = {offset, data, bytes};
  return n_handle_call_wait(h, N_STORE_WRITE, &args, sizeof(args), nullptr);
}

// 問いの答えの NFrame を取る（置き場が足りなければ広げる）。呼び出し側が n_free で返す。
inline n_result store_query(n_handle h, n_text name, struct n_schema schema, uint64_t min_payload,
                            struct n_frame** out, uint64_t* out_bytes = nullptr) {
  uint64_t bytes = sizeof(struct n_frame) + min_payload + 256;
  for (;;) {
    void* mem  = nullptr;
    n_result r = n_alloc(bytes, 0, &mem);
    if (r < 0)
      return r;
    auto* frame = static_cast<struct n_frame*>(mem);
    r           = n_handle_query(h, name, frame, bytes);
    if (r >= 0 && static_cast<uint64_t>(r) > bytes) {
      n_free(frame);
      bytes = static_cast<uint64_t>(r);
      continue;
    }
    if (r < 0 || !n_frame_fits(frame, bytes) || !n_frame_is(frame, schema) || frame->payload_bytes < min_payload) {
      n_free(frame);
      return r < 0 ? r : -N_ERR_CORRUPT;
    }
    *out = frame;
    if (out_bytes)
      *out_bytes = bytes;
    return 0;
  }
}

inline n_result query_handle_path(n_handle h, string& out) {
  struct n_frame* frame = nullptr;
  n_result r            = store_query(h, N_TEXT(N_STORE_QUERY_PATH), N_STORE_PATH_SCHEMA, sizeof(struct n_store_path), &frame);
  if (r < 0)
    return r;
  const auto* ans = static_cast<const struct n_store_path*>(n_frame_payload(frame));
  if (!n_frame_slice_fits(frame, ans->path, 1)) {
    n_free(frame);
    return -N_ERR_CORRUPT;
  }
  n_text t = n_frame_text(frame, ans->path);
  out.assign(reinterpret_cast<const char*>(t.utf8_ptr), t.byte_len);
  n_free(frame);
  return 0;
}

inline n_result query_handle_info(n_handle h, StoreEntry& out) {
  struct n_frame* frame = nullptr;
  n_result r            = store_query(h, N_TEXT(N_STORE_QUERY_INFO), N_STORE_INFO_SCHEMA, sizeof(struct n_store_info), &frame);
  if (r < 0)
    return r;
  const auto* info = static_cast<const struct n_store_info*>(n_frame_payload(frame));
  if (!n_frame_slice_fits(frame, info->type, 1) || !n_frame_slice_fits(frame, info->name, 1)) {
    n_free(frame);
    return -N_ERR_CORRUPT;
  }
  n_text ty     = n_frame_text(frame, info->type);
  n_text nm     = n_frame_text(frame, info->name);
  out.volume_id = info->volume_id;
  out.node_id   = info->node_id;
  out.size      = info->size;
  out.modified  = info->modified;
  out.is_file   = (ty.byte_len == sizeof(N_TYPE_FILE) - 1 &&
                   std::memcmp(ty.utf8_ptr, N_TYPE_FILE, sizeof(N_TYPE_FILE) - 1) == 0);
  out.name.assign(reinterpret_cast<const char*>(nm.utf8_ptr), nm.byte_len);
  n_free(frame);
  return 0;
}

inline n_result query_handle_volume(n_handle h, struct n_store_volume& out) {
  struct n_frame* frame = nullptr;
  n_result r = store_query(h, N_TEXT(N_STORE_QUERY_VOLUME), N_STORE_VOLUME_SCHEMA, sizeof(struct n_store_volume), &frame);
  if (r < 0)
    return r;
  std::memcpy(&out, n_frame_payload(frame), sizeof(out));
  n_free(frame);
  return 0;
}

// プロセスのカレントディレクトリ（operations.cpp で定義）。
n_result get_current_dir(string& out);
n_result set_current_dir(const path& p);

inline bool is_full_drive_path(string_view p) {
  return p.size() >= 3 && ((p[0] | 0x20) >= 'a' && (p[0] | 0x20) <= 'z') && p[1] == ':' &&
         (p[2] == '\\' || p[2] == '/');
}

// UTF-8 の 1 コードポイントを大文字小文字畳み込みで比較する（Unicode 全域対応）。
inline bool same_store_name(string_view a, string_view b) {
  mbstate_t sa = {}, sb = {};
  size_t ia = 0, ib = 0;
  while (ia < a.size() && ib < b.size()) {
    char32_t ca = 0, cb = 0;
    size_t ra = ::mbrtoc32(&ca, a.data() + ia, a.size() - ia, &sa);
    size_t rb = ::mbrtoc32(&cb, b.data() + ib, b.size() - ib, &sb);
    if (ra == 0 || ra > a.size() - ia || rb == 0 || rb > b.size() - ib)
      return false;
    if (std::towlower(static_cast<wint_t>(ca)) != std::towlower(static_cast<wint_t>(cb)))
      return false;
    ia += ra;
    ib += rb;
  }
  return ia == a.size() && ib == b.size();
}

// 区切りを \ へ統一し、"." と ".." と重複区切りを畳み込む。
inline string normalize_nocturne_path(string_view raw) {
  string norm;
  norm.reserve(raw.size());
  for (char c : raw)
    norm.push_back(c == '/' ? '\\' : c);

  string prefix;
  size_t pos = 0;
  if (is_full_drive_path(norm)) {
    prefix.assign(norm.data(), 3); // "C:\"
    pos = 3;
  } else if (!norm.empty() && norm[0] == '\\') {
    prefix = "\\";
    pos    = 1;
  }

  vector<string_view> segs;
  while (pos < norm.size()) {
    while (pos < norm.size() && norm[pos] == '\\')
      ++pos;
    if (pos >= norm.size())
      break;
    size_t start = pos;
    while (pos < norm.size() && norm[pos] != '\\')
      ++pos;
    string_view seg(norm.data() + start, pos - start);
    if (seg == ".")
      continue;
    if (seg == "..") {
      if (!segs.empty() && segs.back() != "..") {
        segs.pop_back();
      } else if (prefix.empty()) {
        segs.push_back(seg);
      }
      continue;
    }
    segs.push_back(seg);
  }

  string out = prefix;
  for (size_t i = 0; i < segs.size(); ++i) {
    if (i > 0)
      out.push_back('\\');
    out.append(segs[i].data(), segs[i].size());
  }
  return out;
}

// base のパスが path の先頭要素列に一致すれば、残りの開始位置（終端なら path.size()）を返す。違えば -1。
inline int64_t path_below(string_view base, string_view full) {
  while (base.size() > 3 && base.back() == '\\')
    base.remove_suffix(1);
  if (base.size() == 3 && is_full_drive_path(base)) {
    if (!is_full_drive_path(full) || ((base[0] | 0x20) != (full[0] | 0x20)))
      return -1;
    return 3;
  }
  size_t i = 0, j = 0;
  for (;;) {
    size_t bi = i, pj = j;
    while (i < base.size() && base[i] != '\\')
      ++i;
    while (j < full.size() && full[j] != '\\')
      ++j;
    if (!same_store_name(base.substr(bi, i - bi), full.substr(pj, j - pj)))
      return -1;
    if (i == base.size()) {
      if (j == full.size())
        return static_cast<int64_t>(j);
      if (full[j] == '\\')
        return static_cast<int64_t>(j + 1);
      return -1;
    }
    if (j == full.size())
      return -1;
    ++i;
    ++j;
  }
}

// p を正規化した完全パス（または相対パス）へ展開する。
inline n_result resolve_full_path(const path& p, string& out) {
  if (p.empty())
    return -N_ERR_NOT_FOUND;
  string_view raw = p.native();
  if (is_full_drive_path(raw)) {
    out = normalize_nocturne_path(raw);
    return 0;
  }
  string cwd;
  n_result r = get_current_dir(cwd);
  if (r < 0) {
    // 基準パスが取れない場合は program からの相対パスとして正規化する。
    out = normalize_nocturne_path(raw);
    return 0;
  }
  string combined = cwd;
  if (!combined.empty() && combined.back() != '\\')
    combined.push_back('\\');
  combined.append(raw.data(), raw.size());
  out = normalize_nocturne_path(combined);
  return 0;
}

// full をプロセスが持つ基準ハンドル base（借り物）と、そこからの相対パス rest に分解する。
inline n_result resolve_to_base(const string& full, n_handle& base, string& rest) {
  const struct n_startup_frame* start = n_process_startup();
  if (!start)
    return -N_ERR_NOT_FOUND;
  if (!is_full_drive_path(full)) {
    if (!start->program)
      return -N_ERR_NOT_FOUND;
    base = start->program;
    rest = full;
    while (!rest.empty() && rest.front() == '\\')
      rest.erase(rest.begin());
    while (!rest.empty() && rest.back() == '\\')
      rest.pop_back();
    return 0;
  }
  n_handle fixed[2]  = {start->program, start->system};
  uint64_t total     = 2 + start->handle_count;
  size_t best_len    = 0;
  bool found         = false;
  for (uint64_t k = 0; k < total; ++k) {
    n_handle h = k < 2 ? fixed[k] : start->handles[k - 2];
    if (!h)
      continue;
    string hpath;
    if (query_handle_path(h, hpath) < 0 || hpath.empty())
      continue;
    int64_t at = path_below(hpath, full);
    if (at >= 0 && (!found || hpath.size() > best_len)) {
      found    = true;
      best_len = hpath.size();
      base     = h;
      rest.assign(full.data() + at, full.size() - static_cast<size_t>(at));
    }
  }
  if (!found)
    return -N_ERR_NOT_FOUND;
  while (!rest.empty() && rest.back() == '\\')
    rest.pop_back();
  return 0;
}

// p を access の権利で開く。
inline n_result open_store_path(const path& p, uint64_t access, OwnedHandle& out) {
  string full;
  n_result r = resolve_full_path(p, full);
  if (r < 0)
    return r;
  n_handle base = 0;
  string rest;
  r = resolve_to_base(full, base, rest);
  if (r < 0)
    return r;
  if (rest.empty()) {
    out.reset(base, false);
    return 0;
  }
  n_handle h = 0;
  r          = n_handle_open(base, text_of(rest), access, nullptr, &h);
  if (r < 0)
    return r;
  out.reset(h, true);
  return 0;
}

// p の親ノード（parent_access の権利）と末尾要素名 leaf を取得する。
inline n_result open_store_parent(const path& p, uint64_t parent_access, OwnedHandle& parent, string& leaf) {
  string full;
  n_result r = resolve_full_path(p, full);
  if (r < 0)
    return r;
  n_handle base = 0;
  string rest;
  r = resolve_to_base(full, base, rest);
  if (r < 0)
    return r;
  if (rest.empty())
    return -N_ERR_INVALID;
  size_t sep = rest.rfind('\\');
  if (sep == string::npos) {
    parent.reset(base, false);
    leaf = std::move(rest);
    return 0;
  }
  n_handle h = 0;
  r          = n_handle_open(base, text_of(string_view(rest).substr(0, sep)), parent_access, nullptr, &h);
  if (r < 0)
    return r;
  parent.reset(h, true);
  leaf.assign(rest.data() + sep + 1, rest.size() - sep - 1);
  return 0;
}

// parent の下に型 type_name の子（またはファイル）を N_STORE_OPEN_* フラグで開く・作る。
inline n_result open_store_child(n_handle parent, string_view name, uint64_t access, uint64_t open_flags,
                                 string_view type_name, OwnedHandle& out) {
  struct n_frame_build b = {};
  uint64_t extra         = (type_name.size() + 7) & ~uint64_t(7);
  auto* open             = static_cast<struct n_store_open*>(n_frame_build_begin(&b, sizeof(struct n_store_open), extra));
  if (!open)
    return -N_ERR_NO_MEMORY;
  open->flags    = open_flags;
  open->type     = n_frame_build_text(&b, text_of(type_name));
  open->lifetime = 0;
  open->id       = 0;

  struct n_frame* params = nullptr;
  uint64_t params_bytes  = 0;
  n_result r = n_frame_build_end(&b, N_STORE_OPEN_SCHEMA, nullptr, 0, &params, &params_bytes);
  if (r < 0)
    return r;
  struct n_frames frames = {params, params_bytes, nullptr, 0};
  n_handle h             = 0;
  r                      = n_handle_open(parent, text_of(name), access, &frames, &h);
  n_free(params);
  if (r < 0)
    return r;
  out.reset(h, true);
  return 0;
}

// ノード h の直下の子を N_STORE_LIST で全件取得する。
inline n_result list_store_children(n_handle h, vector<StoreEntry>& out) {
  out.clear();
  const uint64_t buf_bytes = 65536;
  void* mem                = nullptr;
  n_result r               = n_alloc(buf_bytes, 0, &mem);
  if (r < 0)
    return r;
  string after;
  uint64_t more = 1;
  while (more != 0) {
    struct n_store_list args = {text_of(after), static_cast<struct n_frame*>(mem), buf_bytes};
    r                        = n_handle_call_wait(h, N_STORE_LIST, &args, sizeof(args), &more);
    if (r < 0) {
      n_free(mem);
      return r;
    }
    uint64_t count = static_cast<uint64_t>(r);
    if (count == 0)
      break;
    const auto* frame = static_cast<const struct n_frame*>(mem);
    if (!n_frame_fits(frame, buf_bytes) || !n_frame_is(frame, N_STORE_LIST_SCHEMA) ||
        frame->payload_bytes < count * sizeof(struct n_store_child)) {
      n_free(mem);
      return -N_ERR_CORRUPT;
    }
    const auto* children = static_cast<const struct n_store_child*>(n_frame_payload(frame));
    for (uint64_t i = 0; i < count; ++i) {
      if (!n_frame_slice_fits(frame, children[i].name, 1) || !n_frame_slice_fits(frame, children[i].type, 1)) {
        n_free(mem);
        return -N_ERR_CORRUPT;
      }
      n_text nm = n_frame_text(frame, children[i].name);
      n_text ty = n_frame_text(frame, children[i].type);
      StoreEntry e;
      e.node_id  = children[i].node_id;
      e.size     = children[i].size;
      e.modified = children[i].modified;
      e.is_file  = (ty.byte_len == sizeof(N_TYPE_FILE) - 1 &&
                    std::memcmp(ty.utf8_ptr, N_TYPE_FILE, sizeof(N_TYPE_FILE) - 1) == 0);
      e.name.assign(reinterpret_cast<const char*>(nm.utf8_ptr), nm.byte_len);
      after = e.name;
      out.push_back(std::move(e));
    }
  }
  n_free(mem);
  return static_cast<n_result>(out.size());
}

inline file_type get_file_type(const StoreEntry& e) {
  return e.is_file ? file_type::regular : file_type::directory;
}
inline uintmax_t get_file_size(const StoreEntry& e) { return e.size; }
inline file_time_type get_write_time(const StoreEntry& e) {
  int64_t sec  = e.modified / 1000000000LL;
  int64_t nsec = e.modified % 1000000000LL;
  if (nsec < 0) {
    nsec += 1000000000LL;
    --sec;
  }
  TimeSpec ts = {static_cast<time_t>(sec), static_cast<long>(nsec)};
  if (!fs_time::is_representable(ts))
    return file_time_type::min();
  return fs_time::convert_from_timespec(ts);
}
inline perms get_file_perm(const StoreEntry&) { return perms::all; }

// p が名指す項の状態を取得する。無い項は file_type::not_found で *ec に誤りを残す。
inline file_status entry_status(const path& p, StoreEntry& e, error_code* ec) {
  OwnedHandle h;
  n_result r = open_store_path(p, N_ACCESS_QUERY, h);
  if (r >= 0)
    r = query_handle_info(h.h, e);
  if (r >= 0) {
    if (ec)
      ec->clear();
    return file_status(get_file_type(e), get_file_perm(e));
  }
  error_code m_ec = native_error(r);
  if (ec)
    *ec = m_ec;
  if (r == -N_ERR_NOT_FOUND || r == -N_ERR_WRONG_TYPE)
    return file_status(file_type::not_found);
  ErrorHandler<void> err("status", ec, &p);
  err.report(m_ec, "failed to determine attributes for the specified path");
  return file_status(file_type::none);
}

inline file_status entry_status(const path& p, error_code* ec) {
  StoreEntry e;
  return entry_status(p, e, ec);
}

// このプロセスの一時ノード（program 下の node_temp "tmp"）。
inline n_result temp_folder(string& out) {
  const struct n_startup_frame* start = n_process_startup();
  if (!start || !start->program)
    return -N_ERR_NOT_FOUND;
  OwnedHandle tmp;
  n_result r = open_store_child(
      start->program, "tmp", N_STORE_ACCESS_READ | N_STORE_ACCESS_WRITE | N_ACCESS_QUERY, N_STORE_OPEN_CREATE,
      "node_temp", tmp);
  if (r < 0)
    r = open_store_child(start->program, "tmp", N_STORE_ACCESS_READ | N_ACCESS_QUERY, 0, "node_temp", tmp);
  if (r < 0)
    return r;
  return query_handle_path(tmp.h, out);
}

#elif !defined(_LIBCPP_WIN32API)

#  if defined(DT_BLK)
template <class DirEntT, class = decltype(DirEntT::d_type)>
file_type get_file_type(DirEntT* ent, int) {
  switch (ent->d_type) {
  case DT_BLK:
    return file_type::block;
  case DT_CHR:
    return file_type::character;
  case DT_DIR:
    return file_type::directory;
  case DT_FIFO:
    return file_type::fifo;
  case DT_LNK:
    return file_type::symlink;
  case DT_REG:
    return file_type::regular;
  case DT_SOCK:
    return file_type::socket;
  // Unlike in lstat, hitting "unknown" here simply means that the underlying
  // filesystem doesn't support d_type. Report is as 'none' so we correctly
  // set the cache to empty.
  case DT_UNKNOWN:
    break;
  }
  return file_type::none;
}
#  endif // defined(DT_BLK)

template <class DirEntT>
file_type get_file_type(DirEntT*, long) {
  return file_type::none;
}

inline pair<string_view, file_type> posix_readdir(DIR* dir_stream, error_code& ec) {
  struct dirent* dir_entry_ptr = nullptr;
  errno                        = 0; // zero errno in order to detect errors
  ec.clear();
  if ((dir_entry_ptr = ::readdir(dir_stream)) == nullptr) {
    if (errno)
      ec = capture_errno();
    return {};
  } else {
    return {dir_entry_ptr->d_name, get_file_type(dir_entry_ptr, 0)};
  }
}

#else // _LIBCPP_WIN32API

inline file_type get_file_type(const WIN32_FIND_DATAW& data) {
  if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT && data.dwReserved0 == IO_REPARSE_TAG_SYMLINK)
    return file_type::symlink;
  if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
    return file_type::directory;
  return file_type::regular;
}
inline uintmax_t get_file_size(const WIN32_FIND_DATAW& data) {
  return (static_cast<uint64_t>(data.nFileSizeHigh) << 32) + data.nFileSizeLow;
}
inline file_time_type get_write_time(const WIN32_FIND_DATAW& data) {
  using detail::fs_time;
  const FILETIME& time = data.ftLastWriteTime;
  auto ts              = filetime_to_timespec(time);
  if (!fs_time::is_representable(ts))
    return file_time_type::min();
  return fs_time::convert_from_timespec(ts);
}
inline perms get_file_perm(const WIN32_FIND_DATAW& data) {
  unsigned st_mode = 0555; // Read-only
  if (!(data.dwFileAttributes & FILE_ATTRIBUTE_READONLY))
    st_mode |= 0222; // Write
  return static_cast<perms>(st_mode) & perms::mask;
}

#endif // __nocturne__, !_LIBCPP_WIN32API

#if !defined(__nocturne__)
//                       POSIX HELPERS

using value_type  = path::value_type;
using string_type = path::string_type;

struct FileDescriptor {
  const path& name;
  int fd = -1;
  StatT m_stat;
  file_status m_status;

  template <class... Args>
  static FileDescriptor create(const path* p, error_code& ec, Args... args) {
    ec.clear();
    int fd;
#ifdef _LIBCPP_WIN32API
    // TODO: most of the filesystem implementation uses native Win32 calls
    // (mostly via posix_compat.h). However, here we use the C-runtime APIs to
    // open a file, because we subsequently pass the C-runtime fd to
    // `std::[io]fstream::__open(int fd)` in order to implement copy_file.
    //
    // Because we're calling the windows C-runtime, win32 error codes are
    // translated into C error numbers by the C runtime, and returned in errno,
    // rather than being accessible directly via GetLastError.
    //
    // Ideally copy_file should be calling the Win32 CopyFile2 function, which
    // works on paths, not open files -- at which point this FileDescriptor type
    // will no longer be needed on windows at all.
    fd = ::_wopen(p->c_str(), args...);
#else
    fd = open(p->c_str(), args...);
#endif

    if (fd == -1) {
      ec = capture_errno();
      return FileDescriptor{p};
    }
    return FileDescriptor(p, fd);
  }

  template <class... Args>
  static FileDescriptor create_with_status(const path* p, error_code& ec, Args... args) {
    FileDescriptor fd = create(p, ec, args...);
    if (!ec)
      fd.refresh_status(ec);

    return fd;
  }

  file_status get_status() const { return m_status; }
  StatT const& get_stat() const { return m_stat; }

  bool status_known() const { return filesystem::status_known(m_status); }

  file_status refresh_status(error_code& ec);

  void close() noexcept {
    if (fd != -1) {
#ifdef _LIBCPP_WIN32API
      ::_close(fd);
#else
      ::close(fd);
#endif
      // FIXME: shouldn't this return an error_code?
    }
    fd = -1;
  }

  FileDescriptor(FileDescriptor&& other)
      : name(other.name), fd(other.fd), m_stat(other.m_stat), m_status(other.m_status) {
    other.fd       = -1;
    other.m_status = file_status{};
  }

  ~FileDescriptor() { close(); }

  FileDescriptor(FileDescriptor const&)            = delete;
  FileDescriptor& operator=(FileDescriptor const&) = delete;

private:
  explicit FileDescriptor(const path* p, int descriptor = -1) : name(*p), fd(descriptor) {}
};

inline perms posix_get_perms(const StatT& st) noexcept { return static_cast<perms>(st.st_mode) & perms::mask; }

inline file_status create_file_status(error_code& m_ec, path const& p, const StatT& path_stat, error_code* ec) {
  if (ec)
    *ec = m_ec;
  if (m_ec && (m_ec == errc::no_such_file_or_directory || m_ec == errc::not_a_directory)) {
    return file_status(file_type::not_found);
  } else if (m_ec) {
    ErrorHandler<void> err("posix_stat", ec, &p);
    err.report(m_ec, "failed to determine attributes for the specified path");
    return file_status(file_type::none);
  }
  // else

  file_status fs_tmp;
  auto const mode = path_stat.st_mode;
  if (S_ISLNK(mode))
    fs_tmp.type(file_type::symlink);
  else if (S_ISREG(mode))
    fs_tmp.type(file_type::regular);
  else if (S_ISDIR(mode))
    fs_tmp.type(file_type::directory);
  else if (S_ISBLK(mode))
    fs_tmp.type(file_type::block);
  else if (S_ISCHR(mode))
    fs_tmp.type(file_type::character);
  else if (S_ISFIFO(mode))
    fs_tmp.type(file_type::fifo);
  else if (S_ISSOCK(mode))
    fs_tmp.type(file_type::socket);
  else
    fs_tmp.type(file_type::unknown);

  fs_tmp.permissions(detail::posix_get_perms(path_stat));
  return fs_tmp;
}

inline file_status posix_stat(path const& p, StatT& path_stat, error_code* ec) {
  error_code m_ec;
  if (detail::stat(p.c_str(), &path_stat) == -1)
    m_ec = detail::get_last_error();
  return create_file_status(m_ec, p, path_stat, ec);
}

inline file_status posix_stat(path const& p, error_code* ec) {
  StatT path_stat;
  return posix_stat(p, path_stat, ec);
}

inline file_status posix_lstat(path const& p, StatT& path_stat, error_code* ec) {
  error_code m_ec;
  if (detail::lstat(p.c_str(), &path_stat) == -1)
    m_ec = detail::get_last_error();
  return create_file_status(m_ec, p, path_stat, ec);
}

inline file_status posix_lstat(path const& p, error_code* ec) {
  StatT path_stat;
  return posix_lstat(p, path_stat, ec);
}

// http://pubs.opengroup.org/onlinepubs/9699919799/functions/ftruncate.html
inline bool posix_ftruncate(const FileDescriptor& fd, off_t to_size, error_code& ec) {
  if (detail::ftruncate(fd.fd, to_size) == -1) {
    ec = get_last_error();
    return true;
  }
  ec.clear();
  return false;
}

inline bool posix_fchmod(const FileDescriptor& fd, const StatT& st, error_code& ec) {
  if (detail::fchmod(fd.fd, st.st_mode) == -1) {
    ec = get_last_error();
    return true;
  }
  ec.clear();
  return false;
}

inline bool stat_equivalent(const StatT& st1, const StatT& st2) {
  return (st1.st_dev == st2.st_dev && st1.st_ino == st2.st_ino);
}

inline file_status FileDescriptor::refresh_status(error_code& ec) {
  // FD must be open and good.
  m_status = file_status{};
  m_stat   = {};
  error_code m_ec;
  if (detail::fstat(fd, &m_stat) == -1)
    m_ec = get_last_error();
  m_status = create_file_status(m_ec, name, m_stat, &ec);
  return m_status;
}
#endif // !__nocturne__

} // namespace detail

_LIBCPP_END_NAMESPACE_FILESYSTEM

#endif // FILESYSTEM_FILE_DESCRIPTOR_H
