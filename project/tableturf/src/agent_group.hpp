#pragma once
#include <vector>
#include <type_traits>
#include "board.hpp"
#include "choice.hpp"
#include "deck.hpp"

/**
 * @brief 複数エージェントをグループ化し、バッチ推論（GPU並列等）で一括決定するための基底クラス
 */
template<class stage> class Agent_Group {
public:
  /// グループ内の並列ゲーム数を取得
  virtual int get_group_size() const = 0;

  /// 全ゲームの初手引き直し判定を一括実行
  virtual std::vector<bool> redraws(const std::vector<Deck> &deck) = 0;

  /// 各ゲームのP1デッキを設定
  virtual void set_deck_P1s(const std::vector<Deck> &deck_P1s) = 0;

  /// 各ゲームのP2デッキを設定
  virtual void set_deck_P2s(const std::vector<Deck> &deck_P2s) = 0;

  /// 各ゲームで相手(P2)が使用したカードIDを一括通知する
  virtual void notify_opponent_cards(const std::vector<int> &card_ids) = 0;

  /// 全ゲームの着手手を一括推論して取得
  virtual std::vector<Choice<stage>> get_actions(const std::vector<Board<stage>> &board_P1s, const std::vector<Board<stage>> &board_P2s, const std::vector<Deck> &decks) = 0;

  virtual ~Agent_Group() {}
};