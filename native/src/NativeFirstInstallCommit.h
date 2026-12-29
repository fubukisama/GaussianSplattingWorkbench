// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <string>

namespace gsw::firstinstall {
// Retry only the final same-parent rename. Neither replacing an existing
// installation, copying the tree, nor launching the signed helper is allowed
// here. The caller revalidates its private stage and target on every attempt.
template<class Validate>
DWORD commitFreshDirectory(const std::wstring &stage, const std::wstring &target, Validate validate) {
  for (unsigned attempt = 0;; ++attempt) {
    validate(attempt);
    if (MoveFileExW(stage.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) return ERROR_SUCCESS;
    const DWORD error = GetLastError();
    if (attempt >= 6 || (error != ERROR_SHARING_VIOLATION && error != ERROR_LOCK_VIOLATION &&
                         error != ERROR_ACCESS_DENIED)) return error;
    // A scanner or a just-exited process can briefly prevent a directory
    // rename. A real access denial stays a failure after 1008 ms of backoff.
    Sleep(16UL << attempt);
  }
}
} // namespace gsw::firstinstall
