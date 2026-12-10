#pragma once
// LOCAL (lms-recomp): per-command counters of the deferred command buffer, logged every 2 s by
// IssueSwap when gpu.vulkan.log_frame_stats is on. Used to find what is heavy on tilers (Mali).
#include <array>
#include <atomic>
#include <rex/types.h>

namespace rex::gpu::vulkan::lms_stats {
inline constexpr size_t kMaxCommands = 64;
inline std::array<std::atomic<u64>, kMaxCommands>& Commands() {
  static std::array<std::atomic<u64>, kMaxCommands> c{};
  return c;
}
// Sum of render pass areas in pixels (begin render pass / rendering).
inline std::atomic<u64>& PassPixels() {
  static std::atomic<u64> v{0};
  return v;
}
inline std::atomic<u64>& Submissions() {
  static std::atomic<u64> v{0};
  return v;
}
inline std::atomic<u64>& TextureLoads() {
  static std::atomic<u64> v{0};
  return v;
}
inline std::atomic<u64>& TextureLoadBytes() {
  static std::atomic<u64> v{0};
  return v;
}
inline std::atomic<u64>& Resolves() {
  static std::atomic<u64> v{0};
  return v;
}
}  // namespace rex::gpu::vulkan::lms_stats
