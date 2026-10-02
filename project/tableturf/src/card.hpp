#pragma once
#include <string>

/**
 * @brief ナワバトラーの各カードの情報を保持するクラス
 * 
 * カードの基本属性（名前、縦横サイズ、マス数、SPコスト）および、
 * 4方向の回転パターン（R0: 0度, R90: 90度時計回り, R180: 180度, R270: 270度）
 * におけるグリッド形状とスペシャルマス（SPマス）の位置を事前計算して保持します。
 */
class Card {
public:
  // カードのマス配置の最大サイズ（8x8）
  static constexpr int MAX_H = 8;
  static constexpr int MAX_W = 8;

  const std::u16string NAME; ///< カード名（UTF-16）
  const int H;               ///< 通常向き(R0)での高さ
  const int W;               ///< 通常向き(R0)での幅
  const int N_SQUARE;        ///< カードを構成する総マス数（塗り面積）
  const int SP_COST;         ///< スペシャルアタックに必要なSPポイント数

  // 時計回りにN度回転した時のマス配置（左上詰め）
  // true: マスあり, false: 空き
  bool R0[MAX_H][MAX_W]   = {}; ///< 0度回転（元の向き）[H][W]
  bool R90[MAX_W][MAX_H]  = {}; ///< 90度時計回り [W][H]
  bool R180[MAX_H][MAX_W] = {}; ///< 180度回転 [H][W]
  bool R270[MAX_W][MAX_H] = {}; ///< 270度時計回り [W][H]

  // スペシャルマスの位置（行, 列）。スペシャルマスがないカードは -1
  int R0_SP_H, R0_SP_W;
  int R90_SP_H, R90_SP_W;
  int R180_SP_H, R180_SP_W;
  int R270_SP_H, R270_SP_W;

  /**
   * @param name カード名
   * @param h 元の高さ
   * @param w 元の幅
   * @param n_square マス数
   * @param r0 8x8配列でのマス情報（0: なし, 1: 通常マス, 2: SPマス）
   * @param sp_cost SP発動に必要なコスト
   */
  Card(const std::u16string name, const int h, const int w, const int n_square, const short r0[MAX_H][MAX_W], const int sp_cost);

  /// スペシャルマスを持たない特殊カード（例: ウルトラハンコ等、SPマスなし）判定
  constexpr bool is_special_card() const { return R0_SP_H == -1; }
};

inline Card::Card(const std::u16string name, const int h, const int w, const int n_square, const short r0[MAX_H][MAX_W], const int sp_cost)
  : NAME(name), H(h), W(w), N_SQUARE(n_square), SP_COST(sp_cost),
    R0_SP_H(-1), R0_SP_W(-1), R90_SP_H(-1), R90_SP_W(-1),
    R180_SP_H(-1), R180_SP_W(-1), R270_SP_H(-1), R270_SP_W(-1) {
  // 各マスについて、4方向の回転時の位置を計算して登録
  for (int i = 0; i < h; i++) {
    for (int j = 0; j < w; j++) {
      R0[i][j] = (r0[i][j] != 0);
      R90[j][H - 1 - i] = (r0[i][j] != 0);
      R180[H - 1 - i][W - 1 - j] = (r0[i][j] != 0);
      R270[W - 1 - j][i] = (r0[i][j] != 0);

      // SPマスの位置（セル値 == 2）を各回転角度ごとに記録
      if (r0[i][j] == 2) {
        R0_SP_H = i;
        R0_SP_W = j;
        R90_SP_H = j;
        R90_SP_W = H - 1 - i;
        R180_SP_H = H - 1 - i;
        R180_SP_W = W - 1 - j;
        R270_SP_H = W - 1 - j;
        R270_SP_W = i;
      }
    }
  }
}