#pragma once
#include <utility>
#include "agent.hpp"
#include "board.hpp"
#include "choice.hpp"
#include "deck.hpp"
#include "xorshift64.hpp"

/**
 * @brief ランダムに行動を選択するベースラインAIエージェント
 * 
 * 手札4枚からランダムに1枚を選び、そのカードの合法手（通常置き・SPアタック）の中から
 * 一様ランダムに手を選択します。合法手が1つもない場合のみパスを選択します。
 */
template<class stage> class AI_random : public Agent<stage> {
public:
  AI_random() {}
  bool redraw(const Deck &deck) override { return false; }
  void set_deck_P1(const Deck &deck_P1) override {}
  void set_deck_P2(const Deck &deck_P2) override {}
  Choice<stage> get_action(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) override;
};

template<class stage> Choice<stage> AI_random<stage>::get_action(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) {
  std::vector<std::vector<std::vector<Choice<stage>>>> valid_choices = board_P1.get_valid_choices(true, deck, false);

  // 手札4枚の中からランダムに1枚選択
  int card_index = xorshift64() % 4;
  int choice_SP_off_size = valid_choices[card_index][0].size();
  int choice_SP_on_size = valid_choices[card_index][1].size();

  // パス以外に置けるマスがなければパス
  if (choice_SP_off_size == 0 && choice_SP_on_size == 0) {
    return {deck[card_index], -1, 0};
  }

  // 通常手とSPアタックの中から一様ランダムに選択
  int choice_index = xorshift64() % (choice_SP_off_size + choice_SP_on_size);
  if (choice_index < choice_SP_off_size) {
    return valid_choices[card_index][0][choice_index];
  } else {
    return valid_choices[card_index][1][choice_index - choice_SP_off_size];
  }
}

/// 関数ポインタ（MCTSロールアウト用）として呼び出せるヘルパー関数
template<class stage> Choice<stage> get_action_random(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) {
  static AI_random<stage> agent;
  return agent.get_action(board_P1, board_P2, deck);
}