#pragma once
#include <cstdint>
#include <random>
#include <mutex>

/**
 * @brief 高速な64ビット擬似乱数生成器 (Xorshift64)
 * シミュレーション中の大量のランダム選択（ロールアウトや手札シャッフル）を最速で行うために使用
 */
inline std::uint64_t xorshift64()
{
	static std::random_device rng;
	static std::mt19937_64 engine(rng());
	static std::uint64_t x = engine();
	//排他制御
	// static std::mutex load_mutex;
	// std::lock_guard<std::mutex> guard(load_mutex);

	x ^= x << 13;
	x ^= x >> 7;
	return x ^= x << 17;
}