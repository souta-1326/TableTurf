#pragma once
#include <utility>
#include <climits>
#include "agent.hpp"
#include "board.hpp"
#include "choice.hpp"
#include "deck.hpp"
#include "xorshift64.hpp"

/**
 * @brief 貪欲法（陣地マス数最大化）を用いたベースラインAIエージェント
 * 
 * 戦略:
 * 1. 手札からランダムに1枚のカードを選択する。
 * 2. 通常置きは一様ランダムに選択する。
 * 3. スペシャルアタックは、相手がパスしたと仮定した仮想盤面で自色マス数差（P1マス - P2マス）
 *    が最大となる手を貪欲に選択する（同率時は乱数でタイブレーク）。
 */
template<class stage> class AI_greedy : public Agent<stage> {
public:
  AI_greedy() {}
  bool redraw(const Deck &deck) override { return false; }
  void set_deck_P1(const Deck &deck_P1) override {}
  void set_deck_P2(const Deck &deck_P2) override {}
  Choice<stage> get_action(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) override;
};

template<class stage> Choice<stage> AI_greedy<stage>::get_action(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) {
  // 手札4枚からランダムに1枚選ぶ
  int card_index = xorshift64() % 4;
  int card_id = deck[card_index];

  std::vector<std::vector<Choice<stage>>> valid_choices = board_P1.get_valid_choices(true, card_id, false);
  int choice_SP_off_size = valid_choices[0].size();
  int choice_SP_on_size = valid_choices[1].size();

  // 合法手がなければパス
  if (choice_SP_off_size == 0 && choice_SP_on_size == 0) {
    return {deck[card_index], -1, 0};
  }

  // 通常手とSPアタックを可能行動数に応じた確率で分岐
  int choice_index = xorshift64() % (choice_SP_off_size + choice_SP_on_size);

  if (choice_index < choice_SP_off_size) {
    // 通常手はランダム選択
    return valid_choices[0][choice_index];
  } else {
    // SPアタックは相手パス仮定シミュレーションで最も自陣マスが多くなる手を貪欲選択
    int max_score = INT_MIN, max_score_index = -1;
    for (int i = 0; i < choice_SP_on_size; i++) {
      Board<stage> simulated_board_P1 = board_P1;
      simulated_board_P1.put_P1_card_without_validation(valid_choices[1][i]);
      int now_square_count_diff = simulated_board_P1.square_count_P1() - simulated_board_P1.square_count_P2();
      // 下位ビットに乱数を加えて同率タイブレーク
      int now_score = now_square_count_diff * 65536 + xorshift64() % 65536;
      if (max_score < now_score) {
        max_score = now_score;
        max_score_index = i;
      }
    }
    assert(max_score_index != -1);
    return valid_choices[1][max_score_index];
  }
}

/// MCTSロールアウト方針関数として使用可能なヘルパー関数
template<class stage> Choice<stage> get_action_greedy(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) {
  static AI_greedy<stage> agent;
  return agent.get_action(board_P1, board_P2, deck);
}