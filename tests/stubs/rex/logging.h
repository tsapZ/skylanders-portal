#pragma once
// The SDK's log for a test of a file that only logs with it (where_test): as with the log off, a line's arguments are
// never worked out.

namespace test_stub {
template <typename... Args>
void Ignore(const Args&...) {}
}  // namespace test_stub

#define REXLOG_INFO(...) \
  do {                   \
    if (false) {         \
      ::test_stub::Ignore(__VA_ARGS__); \
    }                    \
  } while (0)
