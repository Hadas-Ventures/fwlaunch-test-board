#pragma once

#include <string_view>

// The roots that fwlaunch.com and its download server chain to. For a board whose factory data
// has no certificate authority of its own, such as one set up for the hosted platform.
std::string_view PlatformRoots();
std::string_view DownloadRoots();
