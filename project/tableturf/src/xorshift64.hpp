#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <random>

namespace tableturf_detail {

/**
 * @brief SplitMix64 ミキサー（スレッドごとの初期シード拡散用）
 */
inline std::uint64_t splitmix64(std::uint64_t z) noexcept {
  z += 0x9e3779b97f4a7c15ULL;
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}

/**
 * @brief スレッドごとに一意かつ非ゼロの64ビット乱数シードを生成する
 *
 * std::random_device の実装がスレッドセーフでない、あるいは固定値を返す環境でも
 * 全スレッドが異なる乱数ストリームを持つよう、アトミック連番と現在時刻を混合して拡散します。
 */
inline std::uint64_t make_thread_seed() {
  static std::atomic<std::uint64_t> counter{0};
  const std::uint64_t id = counter.fetch_add(1, std::memory_order_relaxed);
  const auto now = static_cast<std::uint64_t>(
      std::chrono::high_resolution_clock::now().time_since_epoch().count());
  std::uint64_t rd = 0;
  try {
    std::random_device rng;
    rd = (static_cast<std::uint64_t>(rng()) << 32) ^ static_cast<std::uint64_t>(rng());
  } catch (...) {
    rd = 0x243f6a8885a308d3ULL;
  }
  const std::uint64_t seed = splitmix64(rd ^ now ^ splitmix64(id));
  return seed == 0 ? 88172645463325252ULL : seed;
}

} // namespace tableturf_detail

/**
 * @brief スレッドセーフかつロックフリーな高速64ビット擬似乱数生成器 (Xorshift64)
 *
 * thread_local 状態を用いることで、OpenMP / std::thread の並列実行下でも
 * データ競合やロック待ち・x==0吸収状態を起こさずに高速動作します。
 */
inline std::uint64_t xorshift64() noexcept {
  thread_local std::uint64_t x = tableturf_detail::make_thread_seed();
  x ^= x << 13;
  x ^= x >> 7;
  x ^= x << 17;
  return x;
}
