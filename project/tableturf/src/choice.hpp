#pragma once
#include "stage_database.hpp"
#include "card_database.hpp"

/**
 * @brief プレイヤーが選択する行動（カード、配置、スペシャルアタック有無）を表す構造体
 * 
 * 行動は以下の2通りの表現を持ちます：
 * 1. 内部ID表現: `(card_id, status_id, is_SP_attack)`
 *    - `status_id == -1`: パス
 *    - `status_id >= 0`: ステージごとに事前計算されたカードの合法配置パターン番号（向き＋左上座標）
 * 2. 具体座標表現: `(card_id, direction, pos_H, pos_W, is_pass, is_SP_attack)`
 *    - `direction`: 0 (R0: 0°), 1 (R90: 90°), 2 (R180: 180°), 3 (R270: 270°)
 *    - `pos_H, pos_W`: ステージ盤面におけるカード矩形の左上端の行・列座標 (0-indexed)
 */
template<class stage> struct Choice {
  int card_id;        ///< カードID (1〜N_card, 1-indexed)
  int status_id;      ///< ステージ上の配置状態ID (-1: パス, 0以上: stage::card_status のインデックス)
  bool is_SP_attack;  ///< スペシャルアタックを行うかどうか

  /// 内部ID表現から生成するコンストラクタ
  Choice(const int card_id, const int status_id, const bool is_SP_attack)
    : card_id(card_id), status_id(status_id), is_SP_attack(is_SP_attack) {}

  /// 方向・座標から事前計算IDを引き当てて生成するコンストラクタ
  Choice(const int card_id, const int card_direction, const int card_pos_H, const int card_pos_W, const bool is_pass, const bool is_SP_attack);

  /**
   * @brief 相手（Player 2）視点の行動に座標・向きを点対称反転させたChoiceを生成する
   * 
   * ナワバトラーの盤面は点対称（180度回転）構造になっているため、
   * P1視点での手番決定処理を共通化するために盤面と行動を反転させて処理します。
   * @return 相手視点（180度回転）に変換された Choice
   */
  Choice<stage> swap_player();
};

template<class stage> Choice<stage>::Choice(const int card_id, const int card_direction, const int card_pos_H, const int card_pos_W, const bool is_pass, const bool is_SP_attack)
  : card_id(card_id), is_SP_attack(is_SP_attack) {
  assert(!(is_pass && is_SP_attack)); // パスなのにSPアタックがONならエラー
  if (is_pass) {
    status_id = -1;
  } else {
    // 向きと座標からステージ事前計算テーブルを参照して status_id を取得
    status_id = stage::card_direction_and_place_to_id[card_id][card_direction][card_pos_H][card_pos_W];
    assert(status_id != -1); // 盤面外など不正な置き方を検知
  }
}

template<class stage> Choice<stage> Choice<stage>::swap_player() {
  // パス (status_id == -1) なら反転不要でそのまま返す
  if (status_id == -1) return *this;

  // status_id から P1視点の (カードの向き, 左上の行, 左上の列) を復元
  auto [direction, pos_H, pos_W] = stage::card_status[card_id][status_id];

  // 盤面中心に対する点対称反転（180度回転）
  direction = (direction + 2) % 4;

  // 盤面サイズ (stage::h, stage::w) およびカード矩形サイズに応じて、
  // 右下基準から新しい左上座標を算出
  pos_H = (stage::h - pos_H - 1) - ((direction % 2 == 0 ? cards[card_id].H : cards[card_id].W) - 1);
  pos_W = (stage::w - pos_W - 1) - ((direction % 2 == 0 ? cards[card_id].W : cards[card_id].H) - 1);

  // 反転後の向きと座標から対応する status_id を再取得して返す
  return {card_id, stage::card_direction_and_place_to_id[card_id][direction][pos_H][pos_W], is_SP_attack};
}