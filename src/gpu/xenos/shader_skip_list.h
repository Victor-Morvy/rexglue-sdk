#pragma once
// LOCAL FIX (lms-recomp): shader skip list shared by the D3D12 and Vulkan backends.
// LOCAL FIX (lms-recomp): shader skip list. Draws using a listed pixel shader, or a listed vertex
// shader (prefix "vs:"), are dropped. Sources: the gpu.xenos.skip_pixel_shaders setting (comma
// separated pixel shader hashes) plus the file skip_shaders.txt in the working directory, one
// hash per line, '#' starts a comment. The file is re-read about once a second while the game
// runs, so passes can be switched off and on live.
// -------------------------------------------------------------------------------------------------

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <rex/types.h>

namespace rex::gpu::lms {
struct ShaderSkipListState {
  std::vector<u64> ps, vs;
  std::filesystem::file_time_type file_time{};
  bool file_present = false;
  u64 frame = 0;
  bool Contains(const std::vector<u64>& list, u64 hash) const {
    return !list.empty() && std::find(list.begin(), list.end(), hash) != list.end();
  }
};
inline ShaderSkipListState& ShaderSkipList() {
  static ShaderSkipListState state;
  return state;
}
inline void ParseSkipItem(std::string item, ShaderSkipListState& out) {
  const size_t hash_pos = item.find('#');
  if (hash_pos != std::string::npos) item.resize(hash_pos);
  while (!item.empty() && std::isspace(static_cast<unsigned char>(item.back()))) item.pop_back();
  size_t first = 0;
  while (first < item.size() && std::isspace(static_cast<unsigned char>(item[first]))) ++first;
  item.erase(0, first);
  bool vertex = false;
  if (item.rfind("vs:", 0) == 0 || item.rfind("VS:", 0) == 0) {
    vertex = true;
    item.erase(0, 3);
  } else if (item.rfind("ps:", 0) == 0 || item.rfind("PS:", 0) == 0) {
    item.erase(0, 3);
  }
  if (item.empty()) return;
  const u64 hash = std::strtoull(item.c_str(), nullptr, 16);
  if (hash) (vertex ? out.vs : out.ps).push_back(hash);
}
inline void ReloadShaderSkipList(const std::string& setting) {
  ShaderSkipListState& state = ShaderSkipList();
  const bool first = state.frame == 0;
  if (!first && (state.frame++ % 30) != 0) return;
  if (first) state.frame = 1;
  std::error_code ec;
  const std::filesystem::path path("skip_shaders.txt");
  const bool present = std::filesystem::exists(path, ec);
  const auto time = present ? std::filesystem::last_write_time(path, ec)
                            : std::filesystem::file_time_type{};
  if (!first && present == state.file_present && time == state.file_time) return;
  state.file_present = present;
  state.file_time = time;
  ShaderSkipListState fresh;
  size_t pos = 0;
  while (pos < setting.size()) {
    size_t end = setting.find(',', pos);
    if (end == std::string::npos) end = setting.size();
    ParseSkipItem(setting.substr(pos, end - pos), fresh);
    pos = end + 1;
  }
  if (present) {
    std::ifstream file(path);
    std::string line;
    while (std::getline(file, line)) ParseSkipItem(line, fresh);
  }
  state.ps = std::move(fresh.ps);
  state.vs = std::move(fresh.vs);
  REXGPU_INFO("shader skip list: {} pixel, {} vertex", state.ps.size(), state.vs.size());
}
}  // namespace rex::gpu::lms
