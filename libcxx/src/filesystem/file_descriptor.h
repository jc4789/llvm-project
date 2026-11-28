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
#  include <nocturne.h>
#  include <string>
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

// Nocturne's C: holds documents and folders, each described by a struct
// kabi_entry. It has no links, devices, owners or permission bits.

// errno values are the KABI_ERR_* codes; a refused access is permission_denied
// in the filesystem library's terms.
inline error_code native_error(n_result r) {
  if (r == -KABI_ERR_DENIED)
    return make_error_code(errc::permission_denied);
  return error_code(static_cast<int>(-r), generic_category());
}

// The complete path the native API takes for p: a path that is not complete
// is inside the app's current folder. An empty path names nothing.
inline n_result complete_path(const path& p, string& out) {
  if (p.empty())
    return -KABI_ERR_NOT_FOUND;
  for (size_t cap = p.native().size() + 256;; cap *= 2) {
    out.resize(cap);
    n_result r = n_path_complete(p.c_str(), out.data(), cap);
    if (r != -KABI_ERR_TOO_LARGE) {
      out.resize(r < 0 ? 0 : static_cast<size_t>(r));
      return r;
    }
  }
}

// Calls op, a native operation, with the complete path for p.
template <class Op>
n_result with_complete_path(const path& p, Op op) {
  string full;
  n_result r = complete_path(p, full);
  return r < 0 ? r : op(full.c_str());
}

inline file_type get_file_type(const kabi_entry& e) {
  return e.kind == KABI_KIND_FOLDER ? file_type::directory : file_type::regular;
}
inline uintmax_t get_file_size(const kabi_entry& e) { return e.size; }
inline file_time_type get_write_time(const kabi_entry& e) {
  TimeSpec ts = {e.modified, static_cast<long>(e.modified_ns)};
  if (!fs_time::is_representable(ts))
    return file_time_type::min();
  return fs_time::convert_from_timespec(ts);
}
// The system decides each access as it is made, so an entry reports every permission.
inline perms get_file_perm(const kabi_entry&) { return perms::all; }

// The status of the entry p names, which fills e. As on other systems, a
// missing entry is file_type::not_found with its error still set in *ec.
inline file_status entry_status(const path& p, kabi_entry& e, error_code* ec) {
  n_result r = with_complete_path(p, [&](const char* full) { return n_entry_info(full, &e); });
  if (r >= 0) {
    if (ec)
      ec->clear();
    return file_status(get_file_type(e), get_file_perm(e));
  }
  error_code m_ec = native_error(r);
  if (ec)
    *ec = m_ec;
  if (r == -KABI_ERR_NOT_FOUND || r == -KABI_ERR_NOT_FOLDER)
    return file_status(file_type::not_found);
  ErrorHandler<void> err("status", ec, &p);
  err.report(m_ec, "failed to determine attributes for the specified path");
  return file_status(file_type::none);
}

inline file_status entry_status(const path& p, error_code* ec) {
  kabi_entry e;
  return entry_status(p, e, ec);
}

// An open document. Closing it saves what was written, and an
// KABI_DOCUMENT_REPLACE document's new content takes the place of the old.
struct Document {
  n_handle h;

  explicit Document(n_handle handle) : h(handle) {}
  Document(const Document&)            = delete;
  Document& operator=(const Document&) = delete;
  ~Document() { close(); }

  n_result close() {
    n_result r = h >= 0 ? n_handle_close(h) : 0;
    h          = -1;
    return r;
  }
};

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
