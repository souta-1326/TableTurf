#pragma once
#include <utility>
#include <climits>
#include "agent.hpp"
#include "board.hpp"
#include "choice.hpp"
#include "deck.hpp"
#include "xorshift64.hpp"

/**
 * @brief ターン経過に応じたSP価値重み付け評価を行う発展版貪欲AIエージェント
 * 
 * 特徴:
 * - 序盤はSPポイントの価値を高く評価（12.0〜10.0）し、終盤になるにつれてSPの価値を逓減（0.0）させます。
 * - 評価式: `(マス数差) + (SPポイント差) * SP_point_value[turn]`
 * - 通常置き・SPアタックの全候補手の中から、この評価値を最大化する手を貪欲に選択します。
 */
template<class stage> class AI_greedy2 : public Agent<stage> {
public:
  AI_greedy2() {}
  bool redraw(const Deck &deck) override { return false; }
  void set_deck_P1(const Deck &deck_P1) override {}
  void set_deck_P2(const Deck &deck_P2) override {}
  Choice<stage> get_action(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) override;
};

template<class stage> Choice<stage> AI_greedy2<stage>::get_action(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) {
  // 各ターンにおけるSPポイント1点あたりの価値換算テーブル (ターン1〜12)
  constexpr float SP_point_value[Board<stage>::TURN_MAX + 1] = {12.0f, 11.5f, 10.8f, 10.0f, 9.3f, 8.5f, 7.8f, 7.0f, 6.0f, 5.0f, 4.0f, 3.0f, 0.0f};
  float current_SP_point_value = SP_point_value[board_P1.get_current_turn()];

  // 手札からランダムに1枚選ぶ
  int card_index = xorshift64() % 4;
  int card_id = deck[card_index];

  std::vector<std::vector<Choice<stage>>> valid_choices = board_P1.get_valid_choices(true, card_id, false);
  int choice_SP_off_size = valid_choices[0].size();
  int choice_SP_on_size = valid_choices[1].size();

  // 合法手がなければパス
  if (choice_SP_off_size == 0 && choice_SP_on_size == 0) {
    return {deck[card_index], -1, 0};
  }

  int max_score = INT_MIN;
  Choice<stage> best_choice({-1, -1, false});

  // 通常手およびSPアタックの全候補手を仮想シミュレーションして最善手を選択
  for (bool is_SP_attack : {false, true}) {
    for (Choice<stage> &choice : valid_choices[is_SP_attack]) {
      Board<stage> simulated_board_P1 = board_P1;
      simulated_board_P1.put_P1_card_without_validation(choice);

      int now_square_count_diff = simulated_board_P1.square_count_P1() - simulated_board_P1.square_count_P2();
      int now_SP_point_diff = simulated_board_P1.get_SP_point_P1() - simulated_board_P1.get_SP_point_P2();

      // スコア = マス差 + SP差 * ターン重み + 微小乱数タイブレーク
      float now_score = now_square_count_diff + now_SP_point_diff * current_SP_point_value + float(xorshift64() % 65536) / 65536000.0f;
      if (max_score < now_score) {
        max_score = now_score;
        best_choice = choice;
      }
    }
  }

  assert(best_choice.card_id != -1);
  return best_choice;
}

/// MCTSロールアウト方針関数として使用可能なヘルパー関数
template<class stage> Choice<stage> get_action_greedy2(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) {
  static AI_greedy2<stage> agent;
  return agent.get_action(board_P1, board_P2, deck);
}