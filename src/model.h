#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace morph {
inline constexpr int rate = 48000;
inline constexpr int maxSeconds = 120;
enum class Timing { stretch, loop };
struct Audio {
    std::array<std::vector<float>,2> ch;
    int frames() const noexcept { return static_cast<int>(ch[0].size()); }
};
struct Source {
    std::shared_ptr<const Audio> audio;
    std::string path, filename, format, warning;
    int sourceRate = 0, sourceChannels = 0;
    double seconds = 0;
};
using Cancel = std::function<bool()>;
struct Pair { std::shared_ptr<const Audio> ab, ba; };
Pair render(const Audio& a, const Audio& b, float amount01, Timing timing, const Cancel& cancel);
Source decode(const std::string& path, const Cancel& cancel = {});
void writeWav(const std::string& path, const Audio& audio, const Cancel& cancel = {},
              const std::function<void()>& beforeReplace = {});
} // namespace morph
