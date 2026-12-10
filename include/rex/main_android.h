#pragma once
// LOCAL (lms-recomp): Android helpers the inherited Xenia code expects.
#include <android/api-level.h>

namespace rex {
inline int GetAndroidAPILevel() {
  return android_get_device_api_level();
}
}  // namespace rex
