#pragma once
#include <algorithm>
#include <array>
#include <cassert>
#include <initializer_list>
#include <span>
#include <utility>
#include <vector>
#include "xorshift64.hpp"

/**
 * @brief ナワバトラーのデッキ・手札・山札状態を管理するクラス
 * 
 * ナワバトラーのルール:
 * - デッキは合計15枚で構成されます。
 * - 手札は常時4枚です。
 * - 試合は最大12ターン行われ、毎ターン1枚のカードを使用し、山札から1枚補充します。
 * - 初手のみ、手札4枚をすべて山札に戻してシャッフル（引き直し / Redraw）することが1回可能です。
 * 
 * 内部データ構造の工夫:
 * - `std::array<int, 15>` と `int current_turn`（合計64バイト＝CPUキャッシュライン1本・trivially copyable）
 *   のみで構成され、コピーや手札取得時のヒープ確保を完全にゼロにしています。
 * - 配列内のインデックス範囲で状態をO(1)管理しています:
 *   - `[0, 3]`: 現在の手札 (4枚)
 *   - `[4, 15 - current_turn]`: 現在の山札（未ドローのカード）
 *   - `[15 - current_turn + 1, 14]`: 使用済みカード（捨て札）
 */
class Deck {
public:
  static constexpr int N_CARD_IN_DECK = 15; ///< デッキ全体の枚数
  static constexpr int N_CARD_IN_HAND = 4;  ///< 手札の枚数
  static constexpr int TURN_MAX = 12;       ///< ゲームの最大ターン数

private:
  /// デッキ配列 (先頭4枚が手札、中間が山札、末尾が使用済みカード)
  std::array<int, N_CARD_IN_DECK> card_id_in_deck;

  /// 現在のターン数 (1からスタートし、最大12ターン)
  int current_turn;

public:
  /// デフォルトコンストラクタ（サイズ15、-1埋め）
  Deck() noexcept;

  /// 固定長配列・ベクタ・初期化子リストからのコンストラクタ
  Deck(const std::array<int, N_CARD_IN_DECK> &deck) noexcept;
  Deck(const std::vector<int> &deck);
  Deck(std::initializer_list<int> deck);

  /// 使用済みカード（used_cards）が既に指定されている途中状態からDeckを構築
  Deck(const std::array<int, N_CARD_IN_DECK> &deck, const std::vector<int> &used_cards);
  Deck(const std::vector<int> &deck, const std::vector<int> &used_cards);
  Deck(const Deck &deck, const std::vector<int> &used_cards);

  /// デッキの手札をシャッフルし、ターン数を1にリセット（開始時および初手引き直し時）
  void reset();

  /// 最初の手札4枚を明示的に指定してデッキをリセット（テスト・再現用）
  void reset(const std::vector<int> &hand);

  /**
   * @brief 手札のカードをインデックス(0〜3)で選択して盤面へプレイし、山札から1枚補充する
   * @param index 使用する手札の添字 (0 <= index < 4)
   * @param next_card_id 山札から補充するカードのID (-1の場合は山札からランダムにドロー)
   */
  void choose_card_by_index(int index, int next_card_id = -1);

  /**
   * @brief 手札のカードをカードIDで選択してプレイする
   * @param card_id 使用する手札のカードID
   * @param next_card_id 補充するカードID (-1でランダム)
   */
  void choose_card_by_card_id(int card_id, int next_card_id = -1);

  /**
   * @brief 手札が非公開の相手デッキに対し、使用済みとなったカードを記録する
   *
   * 未使用カード全体 [0, N_CARD_IN_DECK - (current_turn - 1)) から card_id を探して
   * 配列末尾の使用済みゾーンへ移動し、current_turn を進めます。
   */
  void mark_card_used(int card_id);

  /**
   * @brief 未使用カード全体から手札4枚をランダムにシャッフルする（ISMCTS決定化用・O(1)）
   */
  void shuffle_hand();

  /// 現在のターン数を取得 (1〜12)
  constexpr int get_current_turn() const noexcept { return current_turn; }

  /// デッキ全体（15枚）への参照をヒープ確保なしで取得
  const std::array<int, N_CARD_IN_DECK> &get_deck() const noexcept { return card_id_in_deck; }

  /// 現在の手札（先頭4枚）をヒープ確保なしで取得
  std::array<int, N_CARD_IN_HAND> get_hand() const noexcept {
    return {card_id_in_deck[0], card_id_in_deck[1], card_id_in_deck[2], card_id_in_deck[3]};
  }

  /// 未使用カード（手札＋山札）へのゼロコピー参照ビューを取得
  std::span<const int> get_unused_span() const noexcept {
    const int n_unused = std::max(0, N_CARD_IN_DECK - current_turn + 1);
    return std::span<const int>(card_id_in_deck.data(), static_cast<size_t>(n_unused));
  }

  /// 現在の山札（手札と使用済み札を除く残り）を取得
  std::vector<int> get_stock() const {
    return {card_id_in_deck.begin() + N_CARD_IN_HAND, card_id_in_deck.begin() + (N_CARD_IN_DECK - current_turn + 1)};
  }

  /// 使用済みカード（捨て札）を取得
  std::vector<int> get_used_card() const {
    return {card_id_in_deck.begin() + (N_CARD_IN_DECK - current_turn + 1), card_id_in_deck.end()};
  }

  const int &operator[](int index) const noexcept { return card_id_in_deck[index]; }
  int &operator[](int index) noexcept { return card_id_in_deck[index]; }
};

inline Deck::Deck() noexcept : current_turn(1) {
  card_id_in_deck.fill(-1);
}

inline Deck::Deck(const std::array<int, N_CARD_IN_DECK> &deck) noexcept
  : card_id_in_deck(deck), current_turn(1) {}

inline Deck::Deck(const std::vector<int> &deck) : current_turn(1) {
  assert(deck.size() == static_cast<size_t>(N_CARD_IN_DECK));
  std::copy(deck.begin(), deck.end(), card_id_in_deck.begin());
}

inline Deck::Deck(std::initializer_list<int> deck) : current_turn(1) {
  assert(deck.size() == static_cast<size_t>(N_CARD_IN_DECK));
  std::copy(deck.begin(), deck.end(), card_id_in_deck.begin());
}

inline Deck::Deck(const std::array<int, N_CARD_IN_DECK> &deck, const std::vector<int> &used_cards)
  : card_id_in_deck(deck), current_turn(1) {
  // 使用済みカードを配列の末尾に移動
  for (int i = 0; i < N_CARD_IN_DECK - current_turn + 1; ) {
    if (std::find(used_cards.begin(), used_cards.end(), card_id_in_deck[i]) != used_cards.end()) {
      std::swap(card_id_in_deck[i], card_id_in_deck[N_CARD_IN_DECK - current_turn]);
      current_turn++;
    } else {
      i++;
    }
  }
  // 残ったカードの中から手札4枚をランダムに選ぶ（Fisher-Yates風シャッフル）
  shuffle_hand();
}

inline Deck::Deck(const std::vector<int> &deck, const std::vector<int> &used_cards)
  : Deck(Deck(deck).get_deck(), used_cards) {}

inline Deck::Deck(const Deck &deck, const std::vector<int> &used_cards)
  : Deck(deck.get_deck(), used_cards) {}

inline void Deck::reset() {
  // 手札4枚をデッキ全15枚からランダムに選別
  for (int i = 0; i < N_CARD_IN_HAND; i++) {
    std::swap(card_id_in_deck[i], card_id_in_deck[i + xorshift64() % (N_CARD_IN_DECK - i)]);
  }
  // ターン数を1に初期化
  current_turn = 1;
}

inline void Deck::reset(const std::vector<int> &hand) {
  // 指定された手札4枚を先頭スロット（0〜3）に集める
  for (int i = 0; i < N_CARD_IN_HAND; i++) {
    int target_index = static_cast<int>(std::find(card_id_in_deck.begin(), card_id_in_deck.end(), hand[i]) - card_id_in_deck.begin());
    assert(target_index < N_CARD_IN_DECK);
    std::swap(card_id_in_deck[i], card_id_in_deck[target_index]);
  }
  current_turn = 1;
}

inline void Deck::choose_card_by_index(int index, int next_card_id) {
  assert(0 <= index && index < N_CARD_IN_HAND);

  // 12ターン目（最終ターン）以外は山札から手札を補充
  if (current_turn < 12) {
    // 補充する山札の位置を決定（指定がなければ山札範囲からランダム選択）
    int next_card_index = 
      (next_card_id == -1 ? 
       N_CARD_IN_HAND + static_cast<int>(xorshift64() % (N_CARD_IN_DECK - N_CARD_IN_HAND - current_turn + 1)) :
       static_cast<int>(std::find(card_id_in_deck.begin(), card_id_in_deck.end(), next_card_id) - card_id_in_deck.begin()));

    assert(N_CARD_IN_HAND <= next_card_index && next_card_index < N_CARD_IN_DECK - current_turn + 1);

    // 1. 使った手札のスロットに、次に引いたカードを入れる
    std::swap(card_id_in_deck[index], card_id_in_deck[next_card_index]);
    // 2. 使った手札を山札範囲外（配列末尾の使用済みゾーン）へ退避
    std::swap(card_id_in_deck[next_card_index], card_id_in_deck[N_CARD_IN_DECK - current_turn]);
  }
  // 次のターンへ
  current_turn++;
}

inline void Deck::choose_card_by_card_id(int card_id, int next_card_id) {
  int index = static_cast<int>(std::find(card_id_in_deck.begin(), card_id_in_deck.begin() + N_CARD_IN_HAND, card_id) - card_id_in_deck.begin());
  assert(index < N_CARD_IN_HAND);
  choose_card_by_index(index, next_card_id);
}

inline void Deck::mark_card_used(int card_id) {
  const int n_unused = N_CARD_IN_DECK - (current_turn - 1);
  assert(n_unused > 0);
  auto it = std::find(card_id_in_deck.begin(), card_id_in_deck.begin() + n_unused, card_id);
  assert(it != card_id_in_deck.begin() + n_unused);
  std::swap(*it, card_id_in_deck[n_unused - 1]);
  current_turn++;
}

inline void Deck::shuffle_hand() {
  const int n_unused = N_CARD_IN_DECK - (current_turn - 1);
  assert(n_unused >= N_CARD_IN_HAND);
  for (int i = 0; i < N_CARD_IN_HAND; i++) {
    std::swap(card_id_in_deck[i], card_id_in_deck[i + xorshift64() % (n_unused - i)]);
  }
}
