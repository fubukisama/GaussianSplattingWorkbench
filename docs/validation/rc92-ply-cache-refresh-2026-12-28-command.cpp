// SPDX-License-Identifier: MIT
// Build only this command dispatcher for the non-windowed Linux checks.
#include "PointCacheRefreshCommand.h"
int main(int argc, char *argv[]) {
  if (auto rc = gsw::tryPointCacheRefreshCommand(argc, argv)) return *rc;
  return 2;
}
