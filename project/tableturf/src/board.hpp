#pragma once
#include <bitset>
#include <vector>
#include <iostream>
#include <cassert>
#include "stage.hpp"
#include "stage_database.hpp"
#include "deck.hpp"
#include "choice.hpp"

/**
 * @file board.hpp
 * @brief ナワバトラー（Tableturf Battle）の盤面状態・ルール進行・ビット演算エンジン
 * 
 * P1: Player 1（自分） / P2: Player 2（相手）
 * 盤面の各マス状態は `std::bitset<N_SQUARE>` で表現され、カード配置や衝突、
 * スペシャルポイント加算（周囲8方向の囲み判定）が超高速なビット演算によって処理されます。
 */
template<class stage> class Board {
public:
  /// ゲームの最大ターン数（12ターン）
  static constexpr int TURN_MAX = 12;

  /// ステージの有効総マス数（bitsetの要素数）
  static constexpr int N_SQUARE = stage::N_SQUARE;

  /// 現在のターン数（1からスタートし、最大12）
  int current_turn;

  /// 各プレイヤーの現在の蓄積SPポイント
  int SP_point_P1, SP_point_P2;

  /// 各プレイヤーがこれまでに消費したSPポイントの累計
  int SP_point_used_P1, SP_point_used_P2;

  /// 各プレイヤーがパスを選択した累計回数（パスするとSPポイントが+1される）
  int pass_time_P1, pass_time_P2;

  /// P1およびP2の陣地マス（通常マス＋SPマスを含むすべての自色マス）
  std::bitset<N_SQUARE> square_P1, square_P2;

  /// P1およびP2のSPマス（スペシャルマス）
  std::bitset<N_SQUARE> square_SP_P1, square_SP_P2;

  /// SPポイントの獲得条件を満たした（周囲8マスがすべて埋まった）SPマス
  std::bitset<N_SQUARE> square_SP_burning_P1, square_SP_burning_P2;

  /// 衝突によって生成された壁マス（同面積のカード同士が衝突したマス）
  std::bitset<N_SQUARE> wall_square;

  /// 壁を含むすべての埋まっているマス（P1通常/SP + P2通常/SP + 壁）
  std::bitset<N_SQUARE> all_square;

  /// スペシャルアタックでも上書き不可能な固いマス（両者のSPマス＋壁）
  std::bitset<N_SQUARE> hard_square;

  /**
   * @brief 各マスについて、周囲8近傍（左上、上、右上、左、右、左下、下、右下）に
   * ブロックまたは盤面外が存在するかを表すビットマスク配列 [8方向]
   */
  std::bitset<N_SQUARE> is_there_a_block_nearby[8];

public:
  /// 初期盤面を構築（初期SPマスを配置し、周囲ブロックビットマスクを初期化）
  Board();

  /// 現在のターン数を取得 (1〜12)
  constexpr int get_current_turn() const { return current_turn; }

  /// 指定プレイヤーが対象カードのSPアタックを発動するためのSPポイントが足りているか判定
  bool is_enough_SP_point(const bool is_placement_P1, const int card_id) const;

  /**
   * @brief カード配置の合法性を判定する
   * 
   * 合法性の条件:
   * 1. パスの場合: SPアタックがOFFであること
   * 2. SPアタックの場合: SPポイントが足りていること
   * 3. 重なり判定: 通常置きは `all_square` と重複不可。SPアタックは `hard_square`（相手SP/自SP/壁）とは重複不可だが通常マスは上書き可能
   * 4. 無駄なSPアタックの除外 (detect_unnessesary_SP_attack に応じる)
   * 5. 接敵判定: 通常置きは自分の陣地（`square_P1/P2`）の隣接マスに接していること。
   *              SPアタックは自分のSPマス（`square_SP_P1/P2`）の隣接マスに接していること。
   * 
   * @param is_placement_P1 P1の手番ならtrue, P2ならfalse
   * @param card_id 配置するカードID
   * @param status_id ステージ事前計算テーブル上の配置ID (-1はパス)
   * @param is_SP_attack スペシャルアタックかどうか
   * @param detect_unnessesary_SP_attack 
   *        0: ルール上可能な手をすべて合法とする
   *        1: どのマスとも重ならない（空き地に撃つ無駄な）SPアタックを除外
   *        2: 相手のマスと重ならない（ほぼ無意味な）SPアタックを除外して探索枝刈り
   */
  constexpr bool is_valid_placement(const bool is_placement_P1, const int card_id, const int card_direction, const int card_pos_H, const int card_pos_W, const bool is_pass, const bool is_SP_attack, const short detect_unnessesary_SP_attack = 2) const noexcept;
  constexpr bool is_valid_placement(const bool is_placement_P1, const int card_id, const int status_id, const bool is_SP_attack, const short detect_unnessesary_SP_attack = 2) const noexcept;
  constexpr bool is_valid_placement(const bool is_placement_P1, const Choice<stage> choice, const short detect_unnessesary_SP_attack = 2) const noexcept;

  /// SPポイント残量チェックを省略した高速版合法判定（探索中の高速化用）
  constexpr bool is_valid_placement_without_SP_point_validation(const bool is_placement_P1, const int card_id, const int status_id, const bool is_SP_attack, const short detect_unnessesary_SP_attack = 2) const noexcept;
  constexpr bool is_valid_placement_without_SP_point_validation(const bool is_placement_P1, const Choice<stage> choice, const short detect_unnessesary_SP_attack = 2) const noexcept;

  /// 特定のカード1枚に対する合法手リストを取得 [SPアタックOFF: 0, SPアタックON: 1]
  std::vector<std::vector<Choice<stage>>> get_valid_choices(const bool is_placement_P1, const int card_id, const bool include_pass = true) const;

  /// 手札4枚それぞれに対する合法手リストを取得 [手札のi番目][SPアタック有無]
  std::vector<std::vector<std::vector<Choice<stage>>>> get_valid_choices(const bool is_placement_P1, const Deck &deck, const bool include_pass = true) const;

  /**
   * @brief 両プレイヤーの選択手を同時に適用して盤面を1ターン進める（合法性チェックなし）
   * 
   * ナワバトラーの同時着地優先度ルール:
   * 1. 互いのカードが被っていない場合: そのまま配置
   * 2. カードの面積（N_SQUARE）が同じ場合: 衝突したマスは「壁マス (wall_square)」になり、どちらの陣地にもならない
   * 3. カードの面積が異なる場合: 面積が小さい方のカードが優先権を持ち、
   *    「小SP > 大SP > 小通常 > 大通常」の順にマスを獲得（上書き）
   * 4. 周囲8マス囲み判定を更新し、新たに囲まれたSPマスについてSPポイントを加算
   */
  void put_both_cards_without_validation(const int card_id_P1, const int card_direction_P1, const int card_pos_H_P1, const int card_pos_W_P1, const bool is_pass_P1, const bool is_SP_attack_P1, const int card_id_P2, const int card_direction_P2, const int card_pos_H_P2, const int card_pos_W_P2, const bool is_pass_P2, const bool is_SP_attack_P2);
  void put_both_cards_without_validation(const Choice<stage> choice_P1, const Choice<stage> choice_P2);
  void put_both_cards_without_validation(const int card_id_P1, const int status_id_P1, const bool is_SP_attack_P1, const int card_id_P2, const int status_id_P2, const bool is_SP_attack_P2);

  /// P1のカードのみを配置する（シミュレーション・ロールアウト等で使用）
  void put_P1_card_without_validation(const int card_id_P1, const int card_direction_P1, const int card_pos_H_P1, const int card_pos_W_P1, const bool is_pass_P1, const bool is_SP_attack_P1);
  void put_P1_card_without_validation(const int card_id_P1, const int status_id_P1, const bool is_SP_attack_P1);
  void put_P1_card_without_validation(const Choice<stage> choice_P1);

  /// P2のカードのみを配置する
  void put_P2_card_without_validation(const int card_id_P2, const int card_direction_P2, const int card_pos_H_P2, const int card_pos_W_P2, const bool is_pass_P2, const bool is_SP_attack_P2);
  void put_P2_card_without_validation(const int card_id_P2, const int status_id_P2, const bool is_SP_attack_P2);
  void put_P2_card_without_validation(const Choice<stage> choice_P2);

  /// 各プレイヤーの現在の獲得マス総数（スコア）
  int square_count_P1() const;
  int square_count_P2() const;

  /// 各プレイヤーの現在のSPポイント数を取得
  int get_SP_point_P1() const { return SP_point_P1; }
  int get_SP_point_P2() const { return SP_point_P2; }

  /**
   * @brief 試合終了時の勝敗結果値を取得する（P1視点）
   * @param diff_bonus マス数差に掛けるボーナス係数（引き分け解消や大差勝ちの奨励用）
   * @return 勝利: +1.0 + diff, 敗北: -1.0 + diff, 引き分け: 0.0 + diff
   */
  float get_final_value(float diff_bonus) const;

  /// コンソールに盤面をANSIカラーエスケープシーケンス付きで可視化出力する
  void show() const;
};

template<class stage> Board<stage>::Board()
  : current_turn(1),
    SP_point_P1(0), SP_point_P2(0),
    SP_point_used_P1(0), SP_point_used_P2(0),
    pass_time_P1(0), pass_time_P2(0) {
  // 初期盤面: ステージ定義に指定されたP1, P2の初期SPマスを点灯
  int p1_start_order = stage::place_to_order[stage::starting_pos_H_P1][stage::starting_pos_W_P1];
  int p2_start_order = stage::place_to_order[stage::starting_pos_H_P2][stage::starting_pos_W_P2];

  square_P1[p1_start_order] = true;
  square_P2[p2_start_order] = true;
  square_SP_P1[p1_start_order] = true;
  square_SP_P2[p2_start_order] = true;
  all_square[p1_start_order] = true;
  all_square[p2_start_order] = true;
  hard_square[p1_start_order] = true;
  hard_square[p2_start_order] = true;

  // 初期盤面の周囲8方向隣接ブロック情報をコピー
  for (int i = 0; i < 8; i++) {
    is_there_a_block_nearby[i] = stage::is_there_a_block_nearby_default[i];
  }
}

template<class stage> bool Board<stage>::is_enough_SP_point(const bool is_placement_P1, const int card_id) const {
  return (is_placement_P1 ? SP_point_P1 : SP_point_P2) >= cards[card_id].SP_COST;
}

template<class stage> constexpr bool Board<stage>::is_valid_placement(const bool is_placement_P1, const int card_id, const int card_direction, const int card_pos_H, const int card_pos_W, const bool is_pass, const bool is_SP_attack, const short detect_unnessesary_SP_attack) const noexcept {
  int status_id = (is_pass ? -1 : stage::card_direction_and_place_to_id[card_id][card_direction][card_pos_H][card_pos_W]);
  // パスでないのに盤面外配置（status_id == -1）なら非合法
  if (!is_pass && status_id == -1) return false;
  return is_valid_placement(is_placement_P1, card_id, status_id, is_SP_attack, detect_unnessesary_SP_attack);
}

template<class stage> constexpr bool Board<stage>::is_valid_placement(const bool is_placement_P1, const int card_id, const int status_id, const bool is_SP_attack, const short detect_unnessesary_SP_attack) const noexcept {
  // パスの場合: SPアタックがOFFなら常に合法
  if (status_id == -1) return !is_SP_attack;

  // SPアタックの場合: コスト不足なら非合法
  if (is_SP_attack && !is_enough_SP_point(is_placement_P1, card_id)) return false;

  const auto &mask = stage::card_placement_mask[card_id][status_id];

  // マス重なり判定:
  // SPアタック時は壁やSPマス（hard_square）との重複不可。通常時はすべての既存マス（all_square）との重複不可
  if ((mask.covered & (is_SP_attack ? hard_square : all_square)).any()) return false;

  // 無駄なSPアタックの除外判定
  if (is_SP_attack && detect_unnessesary_SP_attack >= 1 &&
      (mask.covered & (detect_unnessesary_SP_attack == 2 ? (is_placement_P1 ? square_P2 : square_P1) : (all_square))).none()) {
    return false;
  }

  // 接敵判定:
  // SPアタック時は自色SPマスに隣接している必要があり、通常置き時は自色陣地（通常またはSP）に隣接している必要がある
  return (mask.around &
          (is_placement_P1 ?
           (is_SP_attack ? square_SP_P1 : square_P1) :
           (is_SP_attack ? square_SP_P2 : square_P2))).any();
}

template<class stage> constexpr bool Board<stage>::is_valid_placement(const bool is_placement_P1, const Choice<stage> choice, const short detect_unnessesary_SP_attack) const noexcept {
  return is_valid_placement(is_placement_P1, choice.card_id, choice.status_id, choice.is_SP_attack, detect_unnessesary_SP_attack);
}

template<class stage> constexpr bool Board<stage>::is_valid_placement_without_SP_point_validation(const bool is_placement_P1, const int card_id, const int status_id, const bool is_SP_attack, const short detect_unnessesary_SP_attack) const noexcept {
  if (status_id == -1) return !is_SP_attack;
  const auto &mask = stage::card_placement_mask[card_id][status_id];
  if ((mask.covered & (is_SP_attack ? hard_square : all_square)).any()) return false;
  if (is_SP_attack && detect_unnessesary_SP_attack >= 1 &&
      (mask.covered & (detect_unnessesary_SP_attack == 2 ? (is_placement_P1 ? square_P2 : square_P1) : (all_square))).none()) return false;
  return (mask.around &
          (is_placement_P1 ?
           (is_SP_attack ? square_SP_P1 : square_P1) :
           (is_SP_attack ? square_SP_P2 : square_P2))).any();
}

template<class stage> constexpr bool Board<stage>::is_valid_placement_without_SP_point_validation(const bool is_placement_P1, const Choice<stage> choice, const short detect_unnessesary_SP_attack) const noexcept {
  return is_valid_placement_without_SP_point_validation(is_placement_P1, choice.card_id, choice.status_id, choice.is_SP_attack, detect_unnessesary_SP_attack);
}

template<class stage> std::vector<std::vector<Choice<stage>>> Board<stage>::get_valid_choices(const bool is_placement_P1, const int card_id, const bool include_pass) const {
  std::vector<std::vector<Choice<stage>>> valid_choices(2);
  for (bool is_SP_attack : {false, true}) {
    if (is_SP_attack && !is_enough_SP_point(is_placement_P1, card_id)) continue;
    for (int status_id = (include_pass ? -1 : 0); status_id < stage::card_status_size[card_id]; status_id++) {
      if (is_valid_placement(is_placement_P1, card_id, status_id, is_SP_attack)) {
        valid_choices[is_SP_attack].emplace_back(card_id, status_id, is_SP_attack);
      }
    }
  }
  return valid_choices;
}

template<class stage> std::vector<std::vector<std::vector<Choice<stage>>>> Board<stage>::get_valid_choices(const bool is_placement_P1, const Deck &deck, const bool include_pass) const {
  std::vector<std::vector<std::vector<Choice<stage>>>> valid_choices(4);
  const auto hand = deck.get_hand();
  for (int i = 0; i < Deck::N_CARD_IN_HAND; i++) {
    int card_id = hand[i];
    valid_choices[i] = get_valid_choices(is_placement_P1, card_id, include_pass);
  }
  return valid_choices;
}

template<class stage> void Board<stage>::put_both_cards_without_validation(const int card_id_P1, const int card_direction_P1, const int card_pos_H_P1, const int card_pos_W_P1, const bool is_pass_P1, const bool is_SP_attack_P1, const int card_id_P2, const int card_direction_P2, const int card_pos_H_P2, const int card_pos_W_P2, const bool is_pass_P2, const bool is_SP_attack_P2) {
  put_both_cards_without_validation({card_id_P1, card_direction_P1, card_pos_H_P1, card_pos_W_P1, is_pass_P1, is_SP_attack_P1}, {card_id_P2, card_direction_P2, card_pos_H_P2, card_pos_W_P2, is_pass_P2, is_SP_attack_P2});
}

template<class stage> void Board<stage>::put_both_cards_without_validation(const Choice<stage> choice_P1, const Choice<stage> choice_P2) {
  put_both_cards_without_validation(
    choice_P1.card_id, choice_P1.status_id, choice_P1.is_SP_attack,
    choice_P2.card_id, choice_P2.status_id, choice_P2.is_SP_attack
  );
}

template<class stage> void Board<stage>::put_both_cards_without_validation(const int card_id_P1, const int status_id_P1, const bool is_SP_attack_P1, const int card_id_P2, const int status_id_P2, const bool is_SP_attack_P2) {
  // 1. SPアタックの前処理: コスト消費と相手通常マスの消去
  if (is_SP_attack_P1) {
    assert(status_id_P1 != -1);
    SP_point_used_P1 += cards[card_id_P1].SP_COST;
    square_P2 &= ~stage::card_placement_mask[card_id_P1][status_id_P1].covered; // 相手通常マスを上書きクリア
  }
  if (is_SP_attack_P2) {
    assert(status_id_P2 != -1);
    SP_point_used_P2 += cards[card_id_P2].SP_COST;
    square_P1 &= ~stage::card_placement_mask[card_id_P2][status_id_P2].covered;
  }

  // 2. パス判定（status_id != -1 の分岐内でのみ配置テーブルを参照する）
  if (status_id_P1 == -1 && status_id_P2 == -1) {
    pass_time_P1++; pass_time_P2++;
  } else if (status_id_P1 != -1 && status_id_P2 == -1) {
    pass_time_P2++;
    square_SP_P1 |= stage::card_covered_square_SP[card_id_P1][status_id_P1];
    square_P1 |= stage::card_placement_mask[card_id_P1][status_id_P1].covered;
  } else if (status_id_P1 == -1 && status_id_P2 != -1) {
    pass_time_P1++;
    square_SP_P2 |= stage::card_covered_square_SP[card_id_P2][status_id_P2];
    square_P2 |= stage::card_placement_mask[card_id_P2][status_id_P2].covered;
  } else {
    const std::bitset<N_SQUARE> &card_covered_square_P1 = stage::card_placement_mask[card_id_P1][status_id_P1].covered;
    const std::bitset<N_SQUARE> &card_covered_square_normal_P1 = stage::card_covered_square_normal[card_id_P1][status_id_P1];
    const std::bitset<N_SQUARE> &card_covered_square_SP_P1 = stage::card_covered_square_SP[card_id_P1][status_id_P1];
    const std::bitset<N_SQUARE> &card_covered_square_P2 = stage::card_placement_mask[card_id_P2][status_id_P2].covered;
    const std::bitset<N_SQUARE> &card_covered_square_normal_P2 = stage::card_covered_square_normal[card_id_P2][status_id_P2];
    const std::bitset<N_SQUARE> &card_covered_square_SP_P2 = stage::card_covered_square_SP[card_id_P2][status_id_P2];

    // 3. 両者配置かつ衝突なし
    if ((card_covered_square_P1 & card_covered_square_P2).none()) {
      square_SP_P1 |= card_covered_square_SP_P1;
      square_SP_P2 |= card_covered_square_SP_P2;
      square_P1 |= card_covered_square_P1;
      square_P2 |= card_covered_square_P2;
    }
    // 4. 同面積カードの衝突: 重なったマスは壁化
    else if (cards[card_id_P1].N_SQUARE == cards[card_id_P2].N_SQUARE) {
      wall_square |= (card_covered_square_SP_P1 & card_covered_square_SP_P2) | (card_covered_square_normal_P1 & card_covered_square_normal_P2);
      square_SP_P1 |= card_covered_square_SP_P1 & (~card_covered_square_SP_P2);
      square_SP_P2 |= card_covered_square_SP_P2 & (~card_covered_square_SP_P1);
      square_P1 |= square_SP_P1 | (card_covered_square_normal_P1 & (~card_covered_square_P2));
      square_P2 |= square_SP_P2 | (card_covered_square_normal_P2 & (~card_covered_square_P1));
    }
    // 5. 異面積の衝突 (P1が小、P2が大): 小さい方が優先
    // 優先度: 小SP > 大SP > 小通常 > 大通常
    else if (cards[card_id_P1].N_SQUARE < cards[card_id_P2].N_SQUARE) {
      std::bitset<N_SQUARE> added_square, removed_square;
      // 小SP (P1)
      added_square = card_covered_square_SP_P1;
      square_SP_P1 |= added_square;
      square_P1 |= added_square;
      removed_square = added_square;
      // 大SP (P2)
      added_square = card_covered_square_SP_P2 & (~removed_square);
      square_SP_P2 |= added_square;
      square_P2 |= added_square;
      removed_square |= added_square;
      // 小通常 (P1)
      added_square = card_covered_square_normal_P1 & (~removed_square);
      square_P1 |= added_square;
      removed_square |= added_square;
      // 大通常 (P2)
      added_square = card_covered_square_normal_P2 & (~removed_square);
      square_P2 |= added_square;
    }
    // 6. 異面積の衝突 (P2が小、P1が大)
    else if (cards[card_id_P1].N_SQUARE > cards[card_id_P2].N_SQUARE) {
      std::bitset<N_SQUARE> added_square, removed_square;
      // 小SP (P2)
      added_square = card_covered_square_SP_P2;
      square_SP_P2 |= added_square;
      square_P2 |= added_square;
      removed_square = added_square;
      // 大SP (P1)
      added_square = card_covered_square_SP_P1 & (~removed_square);
      square_SP_P1 |= added_square;
      square_P1 |= added_square;
      removed_square |= added_square;
      // 小通常 (P2)
      added_square = card_covered_square_normal_P2 & (~removed_square);
      square_P2 |= added_square;
      removed_square |= added_square;
      // 大通常 (P1)
      added_square = card_covered_square_normal_P1 & (~removed_square);
      square_P1 |= added_square;
    }
  }

  // 7. 周囲8方向のブロック存在フラグを更新
  if (status_id_P1 != -1) {
    const auto &shifted_P1 = stage::card_shifted_square[card_id_P1][status_id_P1];
    for (int i = 0; i < 8; i++) is_there_a_block_nearby[i] |= shifted_P1[i];
  }
  if (status_id_P2 != -1) {
    const auto &shifted_P2 = stage::card_shifted_square[card_id_P2][status_id_P2];
    for (int i = 0; i < 8; i++) is_there_a_block_nearby[i] |= shifted_P2[i];
  }

  // 8方向すべてブロックで囲まれたマスのビットマスクを計算
  std::bitset<N_SQUARE> are_there_8_blocks_nearby = is_there_a_block_nearby[0];
  for (int i = 1; i < 8; i++) are_there_8_blocks_nearby &= is_there_a_block_nearby[i];

  // 囲まれたSPマスを更新（SPポイント発生マス）
  square_SP_burning_P1 = square_SP_P1 & are_there_8_blocks_nearby;
  square_SP_burning_P2 = square_SP_P2 & are_there_8_blocks_nearby;

  // 上書き不可マス・全マスビットマスクを更新
  hard_square = square_SP_P1 | square_SP_P2 | wall_square;
  all_square = square_P1 | square_P2 | wall_square;

  // SPポイントを更新 (獲得数 = 囲まれたSPマス数 + パス回数 - 消費SP)
  SP_point_P1 = square_SP_burning_P1.count() + pass_time_P1 - SP_point_used_P1;
  SP_point_P2 = square_SP_burning_P2.count() + pass_time_P2 - SP_point_used_P2;

  // ターン数を更新
  current_turn++;

  // 盤面整合性アサーション
  assert((square_P1 & square_SP_P1) == square_SP_P1);
  assert((square_P2 & square_SP_P2) == square_SP_P2);
  assert(((square_P1 | square_SP_P1) & (square_P2 | square_SP_P2)).count() == 0);
  assert((square_SP_burning_P1 & square_SP_P1) == square_SP_burning_P1);
  assert((square_SP_burning_P2 & square_SP_P2) == square_SP_burning_P2);
}

template<class stage> void Board<stage>::put_P1_card_without_validation(const int card_id_P1, const int card_direction_P1, const int card_pos_H_P1, const int card_pos_W_P1, const bool is_pass_P1, const bool is_SP_attack_P1) {
  int status_id_P1 = (is_pass_P1 ? -1 : stage::card_direction_and_place_to_id[card_id_P1][card_direction_P1][card_pos_H_P1][card_pos_W_P1]);
  put_P1_card_without_validation(card_id_P1, status_id_P1, is_SP_attack_P1);
}

template<class stage> void Board<stage>::put_P1_card_without_validation(const int card_id_P1, const int status_id_P1, const bool is_SP_attack_P1) {
  if (status_id_P1 == -1) {
    assert(!is_SP_attack_P1);
    pass_time_P1++;
  } else {
    const std::bitset<N_SQUARE> &card_covered_square_P1 = stage::card_placement_mask[card_id_P1][status_id_P1].covered;
    const std::bitset<N_SQUARE> &card_covered_square_SP_P1 = stage::card_covered_square_SP[card_id_P1][status_id_P1];
    if (is_SP_attack_P1) {
      SP_point_used_P1 += cards[card_id_P1].SP_COST;
      square_P2 &= ~card_covered_square_P1;
    }
    square_SP_P1 |= card_covered_square_SP_P1;
    square_P1 |= card_covered_square_P1;
    const auto &shifted_P1 = stage::card_shifted_square[card_id_P1][status_id_P1];
    for (int i = 0; i < 8; i++) is_there_a_block_nearby[i] |= shifted_P1[i];
  }
  std::bitset<N_SQUARE> are_there_8_blocks_nearby = is_there_a_block_nearby[0];
  for (int i = 1; i < 8; i++) are_there_8_blocks_nearby &= is_there_a_block_nearby[i];
  square_SP_burning_P1 = square_SP_P1 & are_there_8_blocks_nearby;
  square_SP_burning_P2 = square_SP_P2 & are_there_8_blocks_nearby;
  all_square = square_P1 | square_P2 | wall_square;
  SP_point_P1 = square_SP_burning_P1.count() + pass_time_P1 - SP_point_used_P1;
  SP_point_P2 = square_SP_burning_P2.count() + pass_time_P2 - SP_point_used_P2;
}

template<class stage> void Board<stage>::put_P1_card_without_validation(const Choice<stage> choice_P1) {
  put_P1_card_without_validation(choice_P1.card_id, choice_P1.status_id, choice_P1.is_SP_attack);
}

template<class stage> void Board<stage>::put_P2_card_without_validation(const int card_id_P2, const int card_direction_P2, const int card_pos_H_P2, const int card_pos_W_P2, const bool is_pass_P2, const bool is_SP_attack_P2) {
  int status_id_P2 = (is_pass_P2 ? -1 : stage::card_direction_and_place_to_id[card_id_P2][card_direction_P2][card_pos_H_P2][card_pos_W_P2]);
  put_P2_card_without_validation(card_id_P2, status_id_P2, is_SP_attack_P2);
}

template<class stage> void Board<stage>::put_P2_card_without_validation(const int card_id_P2, const int status_id_P2, const bool is_SP_attack_P2) {
  if (status_id_P2 == -1) {
    assert(!is_SP_attack_P2);
    pass_time_P2++;
  } else {
    const std::bitset<N_SQUARE> &card_covered_square_P2 = stage::card_placement_mask[card_id_P2][status_id_P2].covered;
    const std::bitset<N_SQUARE> &card_covered_square_SP_P2 = stage::card_covered_square_SP[card_id_P2][status_id_P2];
    if (is_SP_attack_P2) {
      SP_point_used_P2 += cards[card_id_P2].SP_COST;
      square_P1 &= ~card_covered_square_P2;
    }
    square_SP_P2 |= card_covered_square_SP_P2;
    square_P2 |= card_covered_square_P2;
    const auto &shifted_P2 = stage::card_shifted_square[card_id_P2][status_id_P2];
    for (int i = 0; i < 8; i++) is_there_a_block_nearby[i] |= shifted_P2[i];
  }
  std::bitset<N_SQUARE> are_there_8_blocks_nearby = is_there_a_block_nearby[0];
  for (int i = 1; i < 8; i++) are_there_8_blocks_nearby &= is_there_a_block_nearby[i];
  square_SP_burning_P1 = square_SP_P1 & are_there_8_blocks_nearby;
  square_SP_burning_P2 = square_SP_P2 & are_there_8_blocks_nearby;
  all_square = square_P1 | square_P2 | wall_square;
  SP_point_P1 = square_SP_burning_P1.count() + pass_time_P1 - SP_point_used_P1;
  SP_point_P2 = square_SP_burning_P2.count() + pass_time_P2 - SP_point_used_P2;
}

template<class stage> void Board<stage>::put_P2_card_without_validation(const Choice<stage> choice_P2) {
  put_P2_card_without_validation(choice_P2.card_id, choice_P2.status_id, choice_P2.is_SP_attack);
}

template<class stage> int Board<stage>::square_count_P1() const { return square_P1.count(); }
template<class stage> int Board<stage>::square_count_P2() const { return square_P2.count(); }

template<class stage> float Board<stage>::get_final_value(float diff_bonus) const {
  assert(current_turn > TURN_MAX);
  int square_diff = square_count_P1() - square_count_P2();
  return std::clamp(square_diff, -1, 1) + square_diff * diff_bonus;
}

template<class stage> void Board<stage>::show() const {
  const std::string color_normal_P1 = "\x1b[38;2;237;248;81m";
  const std::string color_SP_P1 = "\x1b[38;2;243;163;58m";
  const std::string color_normal_P2 = "\x1b[38;2;77;91;246m";
  const std::string color_SP_P2 = "\x1b[38;2;117;239;252m";
  const std::string wall_color = "\x1b[38;2;216;216;216m";
  const std::string empty_color = "\x1b[38;2;20;15;39m";
  for (int i = 0; i < stage::h; i++) {
    for (int j = 0; j < stage::w; j++) {
      std::string now_color = empty_color;
      std::string block_char = "■";
      if (stage::exists_square[i][j]) {
        int now_order = stage::place_to_order[i][j];
        if (square_SP_P1[now_order]) now_color = color_SP_P1;
        else if (square_SP_P2[now_order]) now_color = color_SP_P2;
        else if (wall_square[now_order]) now_color = wall_color;
        else if (square_P1[now_order]) now_color = color_normal_P1;
        else if (square_P2[now_order]) now_color = color_normal_P2;
        else now_color = empty_color;
        if (square_SP_burning_P1[now_order] || square_SP_burning_P2[now_order]) block_char = "S";
      }
      std::cout << now_color << block_char << "\x1b[m";
    }
    std::cout << std::endl;
  }
  std::cout << std::endl;
}