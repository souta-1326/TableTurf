#pragma once
#include "card_database.hpp"
#include <array>
#include <bitset>
#include <cassert>
#include <iostream>
#include <tuple>
#include <utility>
#include <vector>

/**
 * @brief ステージごとの形状およびカード配置の事前計算テーブルを保持するクラステンプレート
 * 
 * @tparam ID ステージ固有のID (0: Main_Street, 1: Thunder_Point, など)
 * @tparam H ステージ盤面の外接矩形の行数（高さ）
 * @tparam W ステージ盤面の外接矩形の列数（幅）
 * @tparam N_square 盤面内の有効な総マス数 (bitsetのビット長)
 * 
 * 本クラスはシミュレーションの超高速化のために、各ステージにおける全カード（1〜266）の
 * 全合法配置（向き×左上座標）に対応するビットマスクを事前に全て事前計算（静的初期化）します。
 */
template<int ID, int H, int W, int N_square> class Stage {
public:
  /**
   * @brief 合法手判定で常にセットで参照されるビットマスク組
   * covered（占有全マス）と around（周囲8近傍マス）を連続配置することで
   * is_valid_placement のL1キャッシュ局所性を向上させる
   */
  struct PlacementMask {
    std::bitset<N_square> covered;
    std::bitset<N_square> around;
  };

  /// ステージの初期化（Initializerから呼び出される）
  static void initialize(const bool exists_square[H][W], const int starting_pos_H_P1, const int starting_pos_W_P1, const int starting_pos_H_P2, const int starting_pos_W_P2);

  // Boardクラス等からステージ定数を参照可能にするための定義
  static constexpr int h = H;
  static constexpr int w = W;
  static constexpr int N_SQUARE = N_square;
  
  /**
   * @brief 各カードの盤面上での合法配置数
   * card_status_size[card_id] でアクセス
   */
  static int card_status_size[N_card + 1];

  /**
   * @brief 各合法配置ID (status_id) から (向き, 左上行, 左上列) を逆引きするテーブル
   * card_status[card_id][status_id] -> std::tuple<direction, pos_H, pos_W>
   * 向き: 0: R0, 1: R90, 2: R180, 3: R270
   */
  static std::vector<std::tuple<int, int, int>> card_status[N_card + 1];

  /**
   * @brief (向き, 左上行, 左上列) から status_id を復元する高速参照テーブル
   * ステージからはみ出す無効配置の場合は -1
   */
  static int card_direction_and_place_to_id[N_card + 1][4][H][W];

  /**
   * @brief カード配置時の占有全マス (covered) と周囲8近傍マス (around) のビットマスク組 [card_id][status_id]
   */
  static std::vector<PlacementMask> card_placement_mask[N_card + 1];

  /**
   * @brief カード配置時の通常マスのみを表すビットマスク [card_id][status_id]
   */
  static std::vector<std::bitset<N_square>> card_covered_square_normal[N_card + 1];

  /**
   * @brief カード配置時のSPマスのみを表すビットマスク [card_id][status_id]
   */
  static std::vector<std::bitset<N_square>> card_covered_square_SP[N_card + 1];

  /**
   * @brief 各カードを周囲8方向に平行移動した先のマス目 [card_id][status_id][方向0〜7]
   * SPマスが8方向すべて囲まれたか（SPポイント獲得判定）をbitsetの論理演算で一括判定するために使用
   */
  static std::vector<std::array<std::bitset<N_square>, 8>> card_shifted_square[N_card + 1];

  /**
   * @brief 初期盤面における周囲ブロック判定の初期値 [8方向]
   * 壁やステージ外マス、初期SPマスの隣接情報をあらかじめ設定
   */
  static std::bitset<N_square> is_there_a_block_nearby_default[8];

  /**
   * @brief 矩形領域 (H x W) の各セルが有効なステージマスか (true: マスあり, false: 穴・盤面外)
   */
  static bool exists_square[H][W];

  /// P1およびP2の初期SPマスの行・列座標 (0-indexed)
  static int starting_pos_H_P1, starting_pos_W_P1, starting_pos_H_P2, starting_pos_W_P2;

  /**
   * @brief 2次元座標 (H, W) から 1次元bitset上のマス順序番号 (0〜N_square-1) への変換テーブル
   * マスがない位置は -1
   */
  static int place_to_order[H][W];

  /**
   * @brief 1次元bitset上のマス順序番号から 2次元座標 (行, 列) を復元するテーブル
   */
  static std::pair<int, int> order_to_place[N_square];

private:
  static void order_setting();
  static bool card_is_on_board(int card_id, int card_pos_H, int card_pos_W, int direction);
  static void populate_card_bitsets(int card_id, int status_id, int card_pos_H, int card_pos_W, int direction);
  static void card_setting();
  static void board_default_setting();
};

// staticメンバ変数の実体定義
template<int ID, int H, int W, int N_square> int Stage<ID, H, W, N_square>::card_status_size[N_card + 1] = {};
template<int ID, int H, int W, int N_square> std::vector<std::tuple<int, int, int>> Stage<ID, H, W, N_square>::card_status[N_card + 1] = {};
template<int ID, int H, int W, int N_square> int Stage<ID, H, W, N_square>::card_direction_and_place_to_id[N_card + 1][4][H][W] = {};
template<int ID, int H, int W, int N_square> std::vector<typename Stage<ID, H, W, N_square>::PlacementMask> Stage<ID, H, W, N_square>::card_placement_mask[N_card + 1] = {};
template<int ID, int H, int W, int N_square> std::vector<std::bitset<N_square>> Stage<ID, H, W, N_square>::card_covered_square_normal[N_card + 1] = {};
template<int ID, int H, int W, int N_square> std::vector<std::bitset<N_square>> Stage<ID, H, W, N_square>::card_covered_square_SP[N_card + 1] = {};
template<int ID, int H, int W, int N_square> std::vector<std::array<std::bitset<N_square>, 8>> Stage<ID, H, W, N_square>::card_shifted_square[N_card + 1] = {};
template<int ID, int H, int W, int N_square> std::bitset<N_square> Stage<ID, H, W, N_square>::is_there_a_block_nearby_default[8] = {};
template<int ID, int H, int W, int N_square> bool Stage<ID, H, W, N_square>::exists_square[H][W] = {};
template<int ID, int H, int W, int N_square> int Stage<ID, H, W, N_square>::starting_pos_H_P1 = 0;
template<int ID, int H, int W, int N_square> int Stage<ID, H, W, N_square>::starting_pos_W_P1 = 0;
template<int ID, int H, int W, int N_square> int Stage<ID, H, W, N_square>::starting_pos_H_P2 = 0;
template<int ID, int H, int W, int N_square> int Stage<ID, H, W, N_square>::starting_pos_W_P2 = 0;
template<int ID, int H, int W, int N_square> int Stage<ID, H, W, N_square>::place_to_order[H][W] = {};
template<int ID, int H, int W, int N_square> std::pair<int, int> Stage<ID, H, W, N_square>::order_to_place[N_square] = {};

template<int ID, int H, int W, int N_square> void Stage<ID, H, W, N_square>::order_setting() {
  int order_itr = 0;
  for (int i = 0; i < H; i++) {
    for (int j = 0; j < W; j++) {
      if (exists_square[i][j]) {
        order_to_place[order_itr] = {i, j};
        place_to_order[i][j] = order_itr;
        order_itr++;
      } else {
        place_to_order[i][j] = -1;
      }
    }
  }
}

template<int ID, int H, int W, int N_square> bool Stage<ID, H, W, N_square>::card_is_on_board(int card_id, int card_pos_H, int card_pos_W, int direction) {
  // 指定された向きでのカード矩形の縦横サイズ
  const int current_card_H = ((direction == 0 || direction == 2) ? cards[card_id].H : cards[card_id].W);
  const int current_card_W = ((direction == 0 || direction == 2) ? cards[card_id].W : cards[card_id].H);
  const auto card_exists_square = (direction == 0 ? cards[card_id].R0 : direction == 1 ? cards[card_id].R90 : direction == 2 ? cards[card_id].R180 : cards[card_id].R270);
  for (int i = 0; i < current_card_H; i++) {
    for (int j = 0; j < current_card_W; j++) {
      // カードのマスが存在する場所が、ステージ外または穴なら配置不可
      if (card_exists_square[i][j] && !exists_square[card_pos_H + i][card_pos_W + j]) {
        return false;
      }
    }
  }
  return true;
}

template<int ID, int H, int W, int N_square> void Stage<ID, H, W, N_square>::populate_card_bitsets(int card_id, int status_id, int card_pos_H, int card_pos_W, int direction) {
  const int current_card_H = ((direction == 0 || direction == 2) ? cards[card_id].H : cards[card_id].W);
  const int current_card_W = ((direction == 0 || direction == 2) ? cards[card_id].W : cards[card_id].H);
  const auto card_exists_square = (direction == 0 ? cards[card_id].R0 : direction == 1 ? cards[card_id].R90 : direction == 2 ? cards[card_id].R180 : cards[card_id].R270);
  const int card_SP_H = (direction == 0 ? cards[card_id].R0_SP_H : direction == 1 ? cards[card_id].R90_SP_H : direction == 2 ? cards[card_id].R180_SP_H : cards[card_id].R270_SP_H);
  const int card_SP_W = (direction == 0 ? cards[card_id].R0_SP_W : direction == 1 ? cards[card_id].R90_SP_W : direction == 2 ? cards[card_id].R180_SP_W : cards[card_id].R270_SP_W);

  PlacementMask &mask = card_placement_mask[card_id][status_id];
  std::bitset<N_square> &target_normal = card_covered_square_normal[card_id][status_id];
  std::bitset<N_square> &target_SP = card_covered_square_SP[card_id][status_id];
  std::array<std::bitset<N_square>, 8> &target_shifted = card_shifted_square[card_id][status_id];

  // 周囲8近傍の相対座標（左上、上、右上、左、右、左下、下、右下）
  // 符号反転に対して対称な集合であるため、1回の8方向ループで shifted と around を同時に構築できる
  static constexpr std::pair<int, int> cordinate_diff[8] = {{-1, -1}, {-1, 0}, {-1, 1}, {0, -1}, {0, 1}, {1, -1}, {1, 0}, {1, 1}};

  for (int i = 0; i < current_card_H; i++) {
    for (int j = 0; j < current_card_W; j++) {
      if (!card_exists_square[i][j]) continue;
      const int pos_H = card_pos_H + i;
      const int pos_W = card_pos_W + j;
      assert(exists_square[pos_H][pos_W]);
      const int order = place_to_order[pos_H][pos_W];
      mask.covered[order] = true;
      // SPマスか通常マスかに応じて個別ビットマスクにも記録
      (i == card_SP_H && j == card_SP_W ? target_SP : target_normal)[order] = true;

      for (int k = 0; k < 8; k++) {
        const int ni = pos_H - cordinate_diff[k].first;
        const int nj = pos_W - cordinate_diff[k].second;
        if (0 <= ni && ni < H && 0 <= nj && nj < W && exists_square[ni][nj]) {
          const int neighbor_order = place_to_order[ni][nj];
          target_shifted[k][neighbor_order] = true;
          mask.around[neighbor_order] = true;
        }
      }
    }
  }
}

template<int ID, int H, int W, int N_square> void Stage<ID, H, W, N_square>::card_setting() {
  // 全カード・全向き・全座標の配置IDを初期化 (-1: 配置不可)
  for (int i = 0; i <= N_card; i++) {
    card_status_size[i] = 0;
    for (int j = 0; j < 4; j++) {
      for (int k = 0; k < H; k++) {
        for (int l = 0; l < W; l++) {
          card_direction_and_place_to_id[i][j][k][l] = -1;
        }
      }
    }
  }

  // Pass 1 で合法配置を仮収集して厳密な要素数を確定させ、Pass 2 で必要分だけ確保・生成する
  std::vector<std::tuple<int, int, int>> valid_placements;
  valid_placements.reserve(N_square * 4);

  for (int card_id = 1; card_id <= N_card; card_id++) {
    valid_placements.clear();
    for (int direction = 0; direction < 4; direction++) {
      const int current_card_H = ((direction == 0 || direction == 2) ? cards[card_id].H : cards[card_id].W);
      const int current_card_W = ((direction == 0 || direction == 2) ? cards[card_id].W : cards[card_id].H);
      for (int j = 0; j <= H - current_card_H; j++) {
        for (int k = 0; k <= W - current_card_W; k++) {
          if (card_is_on_board(card_id, j, k, direction)) {
            int status_id = static_cast<int>(valid_placements.size());
            valid_placements.emplace_back(direction, j, k);
            card_direction_and_place_to_id[card_id][direction][j][k] = status_id;
          }
        }
      }
    }

    const int n = static_cast<int>(valid_placements.size());
    card_status_size[card_id] = n;
    card_status[card_id].assign(valid_placements.begin(), valid_placements.end());
    card_placement_mask[card_id].assign(n, PlacementMask{});
    card_covered_square_normal[card_id].assign(n, std::bitset<N_square>{});
    card_covered_square_SP[card_id].assign(n, std::bitset<N_square>{});
    card_shifted_square[card_id].assign(n, std::array<std::bitset<N_square>, 8>{});

    for (int status_id = 0; status_id < n; status_id++) {
      auto [direction, j, k] = card_status[card_id][status_id];
      populate_card_bitsets(card_id, status_id, j, k, direction);
    }
  }
}

template<int ID, int H, int W, int N_square> void Stage<ID, H, W, N_square>::board_default_setting() {
  for (int k = 0; k < 8; k++) {
    is_there_a_block_nearby_default[k].reset();
  }
  static constexpr std::pair<int, int> cordinate_diff[8] = {{-1, -1}, {-1, 0}, {-1, 1}, {0, -1}, {0, 1}, {1, -1}, {1, 0}, {1, 1}};
  for (int i = 0; i < H; i++) {
    for (int j = 0; j < W; j++) {
      if (!exists_square[i][j]) continue;
      for (int k = 0; k < 8; k++) {
        int ni = i + cordinate_diff[k].first, nj = j + cordinate_diff[k].second;
        // 盤面外・穴・または両者の初期SPマスであれば「既にブロックがある」とみなす
        if (ni < 0 || H <= ni || nj < 0 || W <= nj || !exists_square[ni][nj] || (ni == starting_pos_H_P1 && nj == starting_pos_W_P1) || (ni == starting_pos_H_P2 && nj == starting_pos_W_P2)) {
          is_there_a_block_nearby_default[k][place_to_order[i][j]] = true;
        }
      }
    }
  }
}

template<int ID, int H, int W, int N_square> void Stage<ID, H, W, N_square>::initialize(const bool exists_square[H][W], const int starting_pos_H_P1, const int starting_pos_W_P1, const int starting_pos_H_P2, const int starting_pos_W_P2) {
  for (int i = 0; i < H; i++) {
    for (int j = 0; j < W; j++) {
      Stage<ID, H, W, N_square>::exists_square[i][j] = exists_square[i][j];
    }
  }
  Stage<ID, H, W, N_square>::starting_pos_H_P1 = starting_pos_H_P1;
  Stage<ID, H, W, N_square>::starting_pos_W_P1 = starting_pos_W_P1;
  Stage<ID, H, W, N_square>::starting_pos_H_P2 = starting_pos_H_P2;
  Stage<ID, H, W, N_square>::starting_pos_W_P2 = starting_pos_W_P2;
  order_setting();
  card_setting();
  board_default_setting();
}