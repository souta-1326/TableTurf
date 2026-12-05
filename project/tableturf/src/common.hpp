#pragma once
#include <cassert>
#include <random>
#include "choice.hpp"
#include "card.hpp"
#include "board.hpp"
#include "deck.hpp"
#include "xorshift64.hpp"

/**
 * @file common.hpp
 * @brief ニューラルネットワーク入力テンソルの構築、行動空間インデックス変換、方策サンプリング等のユーティリティ
 */

/**
 * @brief ニューラルネットワークへの盤面入力チャンネル数
 * 
 * 内訳 (NN入力内訳.txt 準拠):
 * - ch  0: P1の通常マス (square_P1)
 * - ch  1: P1のSPマス (square_SP_P1)
 * - ch  2: P2の通常マス (square_P2)
 * - ch  3: P2のSPマス (square_SP_P2)
 * - ch  4: 壁および盤面外
 * - ch  5〜16 (12ch): 現在ターン (1〜12ターン目のワンホット)
 * - ch 17〜28 (12ch): P1の蓄積SPポイント数 (1〜12以上を表現)
 * - ch 29〜40 (12ch): P2の蓄積SPポイント数 (1〜12以上を表現)
 * - ch 41〜(40+N_card) (N_card ch): P1の未使用カードID (手札+山札)
 * - ch (41+N_card)〜(40+N_card*2) (N_card ch): P2の未使用カードID (手札+山札)
 * 合計 = 2 + 2 + 1 + 12 + 12*2 + N_card*2
 */
constexpr int INPUT_C = 2 + 2 + 1 + 12 + 12 * 2 + N_card * 2;

/**
 * @brief カード1枚あたりの行動空間サイズ
 * 各座標 (H, W) × 4方向 (R0, R90, R180, R270) × 2 (通常置き / SPアタック) + 1 (パス)
 */
template<class stage> constexpr int ACTION_SPACE_OF_EACH_CARD = stage::h * stage::w * 8 + 1;

/**
 * @brief ChoiceをネットワークのPolicy出力インデックス (0〜N) に変換する
 * @param choice プレイヤーの選択手
 * @return 方策ベクトル内の対応する要素インデックス
 */
template<class stage> int choice_to_policy_action_network_index(const Choice<stage> choice) {
  // パスの場合: カードごとの行動空間の先頭スロット
  if (choice.status_id == -1) {
    return (choice.card_id - 1) * ACTION_SPACE_OF_EACH_CARD<stage>;
  } else {
    auto [direction, h_index, w_index] = stage::card_status[choice.card_id][choice.status_id];
    return
      (choice.card_id - 1) * ACTION_SPACE_OF_EACH_CARD<stage> +
      (choice.is_SP_attack ? 4 * (stage::h * stage::w) : 0) + // SPアタックオフセット
      direction * (stage::h * stage::w) +                     // 向きオフセット
      h_index * stage::w +                                    // 行
      w_index                                                 // 列
      + 1;                                                    // パス分の+1オフセット
  }
}

/**
 * @brief 現在の盤面・手札情報からニューラルネットワーク入力用テンソル配列 (C * H * W) を生成する
 * 
 * @param board 現在の盤面状態
 * @param deck_P1 自分(P1)のデッキ情報
 * @param deck_P2 相手(P2)のデッキ情報
 * @param is_redraw_phase 初手引き直しフェーズか否か
 * @return std::vector<float> フラット化されたテンソル配列 (サイズ: INPUT_C * stage::h * stage::w)
 */
template<class stage> std::vector<float> construct_image_vector(const Board<stage> &board, const Deck &deck_P1, const Deck &deck_P2, bool is_redraw_phase) {
  std::vector<float> state_array(INPUT_C * stage::h * stage::w); // 1次元化

  // 1. マス目の配置情報 (ch 0〜4)
  {
    for (int i = 0; i < stage::h; i++) {
      for (int j = 0; j < stage::w; j++) {
        int channel_index;
        // 盤面外
        if (stage::place_to_order[i][j] == -1) {
          channel_index = 4;
        } else {
          int order = stage::place_to_order[i][j];
          if (board.wall_square[order]) {
            channel_index = 4; // 壁
          } else if (board.square_SP_P1[order]) {
            channel_index = 1; // P1のSPマス
          } else if (board.square_SP_P2[order]) {
            channel_index = 3; // P2のSPマス
          } else if (board.square_P1[order]) {
            channel_index = 0; // P1の通常マス
          } else if (board.square_P2[order]) {
            channel_index = 2; // P2の通常マス
          } else {
            channel_index = -1; // 空きマス（どのチャンネルも立てない）
          }
        }
        if (channel_index != -1) {
          assert(state_array[channel_index * (stage::h * stage::w) + i * stage::w + j] == 0);
          state_array[channel_index * (stage::h * stage::w) + i * stage::w + j] = 1;
        }
      }
    }
  }

  // 2. 経過ターン数 (ch 5〜16)
  if (!is_redraw_phase) {
    assert(1 <= board.get_current_turn() && board.get_current_turn() <= Board<stage>::TURN_MAX);
    int channel_index = 5 + (board.get_current_turn() - 1);
    std::fill(state_array.begin() + channel_index * (stage::h * stage::w),
              state_array.begin() + (channel_index + 1) * (stage::h * stage::w), 1);
  }

  // 3. SPポイント蓄積状況 (P1: ch 17〜28, P2: ch 29〜40)
  {
    // P1のSPポイント（1〜12ポイントを最大12チャンネルで表現）
    int SP_point_P1 = std::min(board.SP_point_P1, 12);
    int ch_start_P1 = 17, ch_end_P1 = 17 + SP_point_P1;
    std::fill(state_array.begin() + ch_start_P1 * (stage::h * stage::w),
              state_array.begin() + ch_end_P1 * (stage::h * stage::w), 1);

    // P2のSPポイント
    int SP_point_P2 = std::min(board.SP_point_P2, 12);
    int ch_start_P2 = 29, ch_end_P2 = 29 + SP_point_P2;
    std::fill(state_array.begin() + ch_start_P2 * (stage::h * stage::w),
              state_array.begin() + ch_end_P2 * (stage::h * stage::w), 1);
  }

  // 4. 未使用カード (P1: ch 41〜40+N_card, P2: ch 41+N_card〜40+2*N_card)
  {
    // P1の未使用カード（手札＋山札）
    std::vector<int> card_id_unused_P1 = deck_P1.get_hand();
    std::vector<int> stock_P1 = deck_P1.get_stock();
    card_id_unused_P1.insert(card_id_unused_P1.end(), stock_P1.begin(), stock_P1.end());
    for (int card_id : card_id_unused_P1) {
      int channel_index = 41 + (card_id - 1); // card_idは1-indexed
      std::fill(state_array.begin() + channel_index * (stage::h * stage::w),
                state_array.begin() + (channel_index + 1) * (stage::h * stage::w), 1);
    }

    // P2の未使用カード（手札＋山札）
    std::vector<int> card_id_unused_P2 = deck_P2.get_hand();
    std::vector<int> stock_P2 = deck_P2.get_stock();
    card_id_unused_P2.insert(card_id_unused_P2.end(), stock_P2.begin(), stock_P2.end());
    for (int card_id : card_id_unused_P2) {
      int channel_index = 41 + N_card + (card_id - 1);
      std::fill(state_array.begin() + channel_index * (stage::h * stage::w),
                state_array.begin() + (channel_index + 1) * (stage::h * stage::w), 1);
    }
  }

  return state_array;
}

/**
 * @brief 2つの std::vector の要素を交互に結合するユーティリティ
 */
template<class T> std::vector<T> incorporate(const std::vector<T> &x, const std::vector<T> &y) {
  assert(x.size() == y.size());
  std::vector<T> ret;
  ret.reserve(x.size() * 2);
  for (size_t i = 0; i < x.size(); i++) {
    ret.emplace_back(x[i]);
    ret.emplace_back(y[i]);
  }
  return ret;
}

/**
 * @brief 各行動の確率分布（policy）に従ってルーレット選択で行動をサンプリングする
 *
 * thread_local な乱数エンジンを使用することでロックフリーかつスレッドセーフに動作します。
 */
template<class stage> Choice<stage> propotional_choice(const std::vector<std::pair<Choice<stage>, float>> &policy_action) {
  assert(!policy_action.empty());
  float sum_policy = 0.0f;
  for (const auto &[choice, policy] : policy_action) {
    if (policy > 0.0f) sum_policy += policy;
  }
  if (sum_policy <= 0.0f) {
    return policy_action[xorshift64() % policy_action.size()].first;
  }

  thread_local std::mt19937_64 engine(tableturf_detail::make_thread_seed());
  std::uniform_real_distribution<float> rnd(0.0f, sum_policy);
  float r = rnd(engine);
  for (const auto &[choice, policy] : policy_action) {
    if (policy <= 0.0f) continue;
    r -= policy;
    if (r <= 0.0f) return choice;
  }
  // 浮動小数点の丸め誤差で末尾まで到達した場合は最後の正の確率要素を返す
  for (auto it = policy_action.rbegin(); it != policy_action.rend(); ++it) {
    if (it->second > 0.0f) return it->first;
  }
  return policy_action.back().first;
}

/**
 * @brief 自己対戦学習用の訓練ターゲット方策ベクトルを構築する
 * 
 * MCTS探索による訪問回数分布 (policy_action_AI) をベースに、
 * 手札内の確率比率を維持した学習用ターゲットを生成します。
 */
template<class stage> std::vector<std::pair<Choice<stage>, float>> construct_policy_action_for_learning(
  const std::vector<std::pair<Choice<stage>, float>> &policy_action_AI,
  const std::vector<std::pair<Choice<stage>, float>> &policy_action_network,
  const Deck &deck) {
  std::vector<int> card_id_in_hand = deck.get_hand();
  std::vector<short> is_in_hand(N_card + 1);
  for (int card_id : card_id_in_hand) is_in_hand[card_id] = true;

  float sum_of_policy_action_network_in_hand = 0;
  for (const auto &[choice, policy] : policy_action_network) {
    if (is_in_hand[choice.card_id]) sum_of_policy_action_network_in_hand += policy;
  }

  std::vector<std::pair<Choice<stage>, float>> policy_action_for_learning;
  policy_action_for_learning.reserve(policy_action_network.size());
  for (const auto &[choice, policy] : policy_action_AI) {
    assert(is_in_hand[choice.card_id]);
    policy_action_for_learning.emplace_back(choice, policy * sum_of_policy_action_network_in_hand);
  }
  return policy_action_for_learning;
}

template<class stage> std::vector<std::pair<Choice<stage>, float>> construct_policy_action_for_learning(
  const std::vector<std::pair<Choice<stage>, float>> &policy_action_network) {
  return {};
}