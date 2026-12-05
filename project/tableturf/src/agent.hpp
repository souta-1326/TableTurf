#pragma once
#include <vector>
#include <type_traits>
#include "board.hpp"
#include "choice.hpp"
#include "deck.hpp"

/**
 * @brief ナワバトラーAIエージェントの抽象基底クラス
 * 
 * 派生クラスで以下の戦略メソッドをオーバーライドします:
 * - `redraw`: 初手引き直しを行うかどうかの判定 (true: 引き直す, false: 維持)
 * - `set_deck_P1` / `set_deck_P2`: 互いのデッキリスト（各15枚）の事前認知
 * - `get_action`: 現在の盤面・手札から次のターンの着手手（Choice）を決定
 */
template<class stage> class Agent {
public:
  /// 初手手札4枚を見て引き直す（シャッフルし直す）か判定
  virtual bool redraw(const Deck &deck) { return false; }

  /// 自分(P1)のデッキを設定
  virtual void set_deck_P1(const Deck &deck_P1) {}

  /// 相手(P2)のデッキを設定
  virtual void set_deck_P2(const Deck &deck_P2) {}

  /// 相手(P2)がそのターンに使用したカードIDを通知する
  virtual void notify_opponent_card(int card_id) {}

  /**
   * @brief 現在の盤面と手札から着手手を決定する
   * @param board_P1 自分(P1)視点の盤面
   * @param board_P2 相手(P2)視点の盤面（点対称）
   * @param deck 自分の現在のデッキ状態（手札・山札）
   * @return 選択した行動 (Choice)
   */
  virtual Choice<stage> get_action(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) { return {-1, -1, false}; }

  virtual ~Agent() {}
};