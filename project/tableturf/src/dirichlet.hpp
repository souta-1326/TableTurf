#pragma once
#include <algorithm>
#include <numeric>
#include <random>
#include <vector>
#include "xorshift64.hpp"

/**
 * @brief MCTS探索時のルート探索多様化のためのディリクレノイズベクトルを生成する
 *
 * thread_local な乱数エンジンとローカル分布オブジェクトを使用するため、
 * ロック不要でスレッドセーフかつ呼び出しごとの alpha 値を正確に反映します。
 *
 * @param alpha ディリクレ分布パラメータ（AlphaZeroでは一般に0.15〜0.3）
 * @param length ベクトルの次元数（行動候補数）
 * @return std::vector<float> 総和が1.0に正規化されたノイズベクトル
 */
inline std::vector<float> dirichlet_noise(float alpha, int length) {
  if (length <= 0) return {};

  thread_local std::mt19937_64 mt(tableturf_detail::make_thread_seed());
  std::gamma_distribution<float> gamma(alpha, 1.0f);

  std::vector<float> x(length);
  for (int i = 0; i < length; i++) {
    x[i] = gamma(mt);
  }

  const float sum_x = std::accumulate(x.begin(), x.end(), 0.0f);
  if (sum_x <= 0.0f) {
    // 極小alphaによるアンダーフロー時のゼロ除算を防止
    std::fill(x.begin(), x.end(), 1.0f / static_cast<float>(length));
    return x;
  }

  for (int i = 0; i < length; i++) {
    x[i] /= sum_x;
  }

  return x;
}
