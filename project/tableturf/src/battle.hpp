#pragma once
#include <iostream>
#include <string>
#include "board.hpp"
#include "choice.hpp"
#include "deck.hpp"
#include "agent.hpp"
#include "print_board_log.hpp"

/**
 * @brief 2つのエージェント間で1試合（最大12ターン）の対戦シミュレーションを実行する
 * 
 * 進行フロー:
 * 1. エージェントへ互いのデッキ構成（15枚）を事前通知
 * 2. 各自デッキをシャッフル
 * 3. 初手手札4枚を見て、各自1回のみ引き直し（Redraw）を実行可能
 * 4. ターン1〜12のループ:
 *    - 各エージェントが独立に着手手を決定 (P1視点 / P2視点)
 *    - 合法性のアサーション
 *    - 盤面へ両者のカードを同時着地 (`put_both_cards_without_validation`)
 *    - 使用手札を山札から1枚補充 (`choose_card_by_card_id`)
 *    - 各ターンの盤面ログを記録
 * 5. 全12ターンの盤面ログ履歴を返却
 * 
 * @tparam stage 対戦ステージ型 (例: Main_Street)
 * @tparam C1 P1エージェント型
 * @tparam C2 P2エージェント型
 * @return std::vector<Board<stage>> ターン0（初期盤面）からターン12までの全盤面履歴
 */
template<class stage, class C1, class C2> std::vector<Board<stage>> Battle(C1 &agent_P1, C2 &agent_P2, Deck deck_P1, Deck deck_P2) {
  // board_P1はP1視点、board_P2はP2視点（点対称）の盤面
  Board<stage> board_P1, board_P2;
  std::vector<Board<stage>> board_P1_log(Board<stage>::TURN_MAX + 1); // 盤面履歴ログ
  
  // agentに互いのデッキ情報を通知
  agent_P1.set_deck_P1(deck_P1);
  agent_P1.set_deck_P2(deck_P2);
  agent_P2.set_deck_P1(deck_P2);
  agent_P2.set_deck_P2(deck_P1);

  // 試合開始: デッキをシャッフル
  deck_P1.reset();
  deck_P2.reset();

  // 初手引き直し判定（任意で1度のみ）
  if (agent_P1.redraw(deck_P1)) deck_P1.reset();
  if (agent_P2.redraw(deck_P2)) deck_P2.reset();

  board_P1_log[0] = board_P1;
  print_board_log(board_P1, deck_P1, deck_P2);

  // 12ターンの対戦ループ
  for (int current_turn = 1; current_turn <= Board<stage>::TURN_MAX; current_turn++) {
    Choice<stage> choice_P1 = agent_P1.get_action(board_P1, board_P2, deck_P1);
    Choice<stage> choice_P2 = agent_P2.get_action(board_P2, board_P1, deck_P2);

    // 合法手チェック
    assert(board_P1.is_valid_placement(true, choice_P1));
    assert(board_P1.is_valid_placement(false, choice_P2.swap_player()));
    assert(board_P2.is_valid_placement(false, choice_P1.swap_player()));
    assert(board_P2.is_valid_placement(true, choice_P2));

    // 両者のカードを同時配置
    board_P1.put_both_cards_without_validation(choice_P1, choice_P2.swap_player());
    board_P2.put_both_cards_without_validation(choice_P2, choice_P1.swap_player());

    // 使用手札を山札から補充し、相手の使用カードをエージェントへ通知
    deck_P1.choose_card_by_card_id(choice_P1.card_id);
    deck_P2.choose_card_by_card_id(choice_P2.card_id);
    agent_P1.notify_opponent_card(choice_P2.card_id);
    agent_P2.notify_opponent_card(choice_P1.card_id);

    // 盤面ログを記録
    board_P1_log[current_turn] = board_P1;
    print_board_log(board_P1, deck_P1, deck_P2);
  }

  return board_P1_log;
}