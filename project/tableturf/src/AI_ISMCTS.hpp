#pragma once
#include <utility>
#include <unordered_map>
#include <numeric>
#include "agent.hpp"
#include "AI_random.hpp"
#include "AI_greedy.hpp"
#include "AI_greedy2.hpp"
#include "board.hpp"
#include "choice.hpp"
#include "deck.hpp"
#include "hash.hpp"
#include "xorshift64.hpp"

/**
 * @file AI_ISMCTS.hpp
 * @brief 不完全情報モンテカルロ木探索（ISMCTS: Information Set Monte Carlo Tree Search）によるナワバトラーAI
 * 
 * ナワバトラーは「相手の手札4枚が見えず、残りの山札から配られている」という不完全情報同時手番ゲームです。
 * 本クラスは以下のISMCTSアルゴリズムによって最善手を探索します:
 * 
 * 1. 決定化 (Determinization):
 *    各シミュレーションの開始時に、相手の既知の使用済みカードを除いた残り山札から
 *    相手の手札4枚をランダムにサンプリングし、完全情報状態の仮想ゲームインスタンスを生成します。
 * 
 * 2. 選択 (Selection):
 *    ルートノードから木を下りながら、UCB1スコア `W/N + sqrt(2 * ln(N_parent) / N)` を最大化する手を
 *    両プレイヤーそれぞれ選択します。この際、サンプリングされた現在手札に存在するカードかつ
 *    盤面上で合法な手のみを候補とします。
 * 
 * 3. 展開 (Expansion):
 *    まだ木に存在しない手番の組み合わせに到達した場合、新規ノードを作成して木を拡張します。
 * 
 * 4. 評価 / ロールアウト (Evaluation):
 *    終局（ターン12）まで軽量な貪欲ヒューリスティック（evaluator）を用いてプレイアウトし、
 *    最終マス数差から勝敗報酬（+1.0 / -1.0 + diff_bonus）を算出します。
 * 
 * 5. バックプロパゲーション (Backup):
 *    経路上の各ノードに対して、訪問回数 N を +1、P1には得点 +value、P2には -value を加算します。
 * 
 * 全シミュレーション終了後、訪問回数 N_P1 が最大となった行動を着手手として返します。
 */
template<class stage> class AI_ISMCTS : public Agent<stage> {
private:
  int num_simulations;  ///< 1手あたりのMCTSシミュレーション回数
  float diff_bonus;     ///< マス数差に掛けるボーナス係数（勝敗評価の整形）
  Choice<stage>(*evaluator)(const Board<stage>&, const Board<stage>&, const Deck&); ///< ロールアウト評価方針関数

  Board<stage> root_board_P1, root_board_P2; ///< 探索開始時のルート盤面
  int root_pos = 0;                          ///< 現在のルートノード番号（通常は0）
  int before_root_current_turn = -1;         ///< 前回呼び出し時のターン数
  int root_current_turn;                     ///< 探索対象の現在ターン数（0はredrawフェーズ）
  bool did_redraw_deck = false;              ///< 初手引き直しを実行したか

  Deck deck_P1; ///< 自分のデッキ（手札が確定）
  Deck deck_P2; ///< 相手のデッキ（手札は非公開・推定対象）

  bool logging; ///< デバッグログ出力フラグ

  /**
   * @brief 全可能行動のリスト [0 .. valid_actions_P.size()-1]
   * デッキ内全15枚の全配置パターン（通常置き＋SPアタック）をフラットに保持
   */
  std::vector<Choice<stage>> valid_actions_P1, valid_actions_P2;

  /**
   * @brief カードID・SP有無から valid_actions の開始インデックスを逆引きするテーブル
   * [card_id][is_SP_attack] -> 開始index
   */
  std::vector<std::vector<int>> valid_actions_start_index_P1, valid_actions_start_index_P2;

  /**
   * @brief ノードごとの各行動の累積価値 W (Total action-value)
   * W_P1[node_pos][action_idx]: ノード node_pos で action_idx を選択した際の累積報酬
   */
  std::vector<std::vector<float>> W_P1, W_P2;

  /**
   * @brief ノードごとの各行動の訪問回数 N (Visit count)
   */
  std::vector<std::vector<int>> N_P1, N_P2;

  /**
   * @brief 各ノードの親情報: parent_pos[child_pos] = {親ノードpos, 親でのP1選択index, 親でのP2選択index}
   */
  std::vector<std::tuple<int, int, int>> parent_pos;

  /**
   * @brief 子ノードへの遷移マップ: pos_map[{parent_pos, action_idx_P1, action_idx_P2}] = child_pos
   */
  std::unordered_map<std::tuple<int, int, int>, int, hash_tuple> pos_map;

  int used_node_count = 0; ///< 探索で実際に展開・参照されたノード数

  /// UCB1スコア計算
  float UCB_score(float w, int n, int n_parent) const;

  /// Choiceから W, N 配列を参照するための行動インデックスを算出
  constexpr int choice_to_valid_actions_index(const bool is_placement_P1, Choice<stage> choice) const;

  /// ルートから木を下り、展開すべき葉ノードとシミュレーション状態を返す
  std::tuple<int, int, int, Board<stage>, Board<stage>, Deck, Deck> selection();
  
  /// ロールアウトシミュレーションを実行して終局時のP1評価値を返す
  float evaluation(Board<stage> leaf_board_P1, Board<stage> leaf_board_P2, Deck leaf_deck_P1, Deck leaf_deck_P2);

  /// 葉ノードから子ノードを新規作成
  void expansion(const int leaf_pos, const int leaf_index_P1, const int leaf_index_P2);

  /// 評価値をルートまで逆伝播して W と N を更新
  void backup(const int leaf_pos, const int leaf_index_P1, const int leaf_index_P2, const float value_P1);
  
  /// selection -> expansion -> evaluation -> backup の1サイクルを実行
  void simulate();

  /// 探索木を初期化し、ルートノードを設定
  void set_root(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck);

public:
  AI_ISMCTS(int num_simulations, float diff_bonus = 0, Choice<stage>(*evaluator)(const Board<stage>&, const Board<stage>&, const Deck&) = get_action_greedy<stage>, bool logging = false);
  bool redraw(const Deck &deck) override;
  void set_deck_P1(const Deck &deck_P1) override;
  void set_deck_P2(const Deck &deck_P2) override;
  void notify_opponent_card(int card_id) override { deck_P2.mark_card_used(card_id); }
  Choice<stage> get_action(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) override;
};

template<class stage> AI_ISMCTS<stage>::AI_ISMCTS(int num_simulations, float diff_bonus, Choice<stage>(*evaluator)(const Board<stage>&, const Board<stage>&, const Deck&), bool logging)
  : num_simulations(num_simulations), diff_bonus(diff_bonus), evaluator(evaluator), logging(logging),
    valid_actions_start_index_P1(N_card + 1, std::vector<int>(2, -1)),
    valid_actions_start_index_P2(N_card + 1, std::vector<int>(2, -1)) {
  W_P1.reserve(num_simulations + 1); W_P2.reserve(num_simulations + 1);
  N_P1.reserve(num_simulations + 1); N_P2.reserve(num_simulations + 1);
  parent_pos.reserve(num_simulations + 1);
  pos_map.reserve(num_simulations + 2);
}

template<class stage> float AI_ISMCTS<stage>::UCB_score(float w, int n, int n_parent) const {
  // 未訪問ノードには無限大相当の大きな値＋微小乱数を与えて優先探索
  return n == 0 ? 1e9f + (xorshift64() % (1 << 16)) : (w / n) + std::sqrt(2.0f * std::log((float)n_parent) / n);
}

template<class stage> constexpr int AI_ISMCTS<stage>::choice_to_valid_actions_index(const bool is_placement_P1, Choice<stage> choice) const {
  return (is_placement_P1 ? valid_actions_start_index_P1 : valid_actions_start_index_P2)[choice.card_id][choice.is_SP_attack]
         + (choice.is_SP_attack ? 0 : 1) + choice.status_id;
}

template<class stage> std::tuple<int, int, int, Board<stage>, Board<stage>, Deck, Deck> AI_ISMCTS<stage>::selection() {
  Board<stage> simulated_board_P1 = root_board_P1, simulated_board_P2 = root_board_P2;
  // P1の手札は確定、P2の手札は未使用カードからランダムに決定化（Determinization・O(1)）
  Deck simulated_deck_P1 = deck_P1, simulated_deck_P2 = deck_P2;
  simulated_deck_P2.shuffle_hand();
  assert(simulated_deck_P1.get_current_turn() == std::max(1, root_current_turn));
  assert(simulated_deck_P2.get_current_turn() == std::max(1, root_current_turn));

  int now_pos = root_pos;
  while (true) {
    // ノード初回訪問時に行動数分の配列を確保
    if (W_P1[now_pos].empty()) {
      W_P1[now_pos].resize(valid_actions_P1.size());
      N_P1[now_pos].resize(valid_actions_P1.size());
      W_P2[now_pos].resize(valid_actions_P2.size());
      N_P2[now_pos].resize(valid_actions_P2.size());
      used_node_count++;
    }
    int n_parent = std::accumulate(N_P1[now_pos].begin(), N_P1[now_pos].end(), 0);

    int chosen_index_P1 = -1, chosen_index_P2 = -1;
    std::array<int, Deck::N_CARD_IN_HAND> hand_P1 = simulated_deck_P1.get_hand();
    std::array<int, Deck::N_CARD_IN_HAND> hand_P2 = simulated_deck_P2.get_hand();
    bool is_redraw_phase = (root_current_turn == 0 && now_pos == 0);
    if (is_redraw_phase) assert(W_P1[now_pos].size() == 2 && W_P2[now_pos].size() == 1);

    // P1とP2の行動をそれぞれUCBスコア最大化基準で選択
    std::tuple<bool, int&, std::array<int, Deck::N_CARD_IN_HAND>&, std::vector<float>&, std::vector<int>&, std::vector<Choice<stage>>&> looper[2] = {
      {true, chosen_index_P1, hand_P1, W_P1[now_pos], N_P1[now_pos], valid_actions_P1},
      {false, chosen_index_P2, hand_P2, W_P2[now_pos], N_P2[now_pos], valid_actions_P2}
    };
    for (auto [is_placement_P1, chosen_index, hand, W, N, valid_actions] : looper) {
      float max_UCB_score = -1e9f;
      if (is_redraw_phase) {
        for (size_t i = 0; i < W.size(); i++) {
          float now_UCB_score = UCB_score(W[i], N[i], n_parent);
          if (max_UCB_score < now_UCB_score) {
            max_UCB_score = now_UCB_score;
            chosen_index = (int)i;
          }
        }
      } else {
        // 現在の手札にあり、かつ盤面で合法な手のみを走査
        for (int card_id : hand) {
          for (bool is_SP_attack : {false, true}) {
            if (is_SP_attack && !simulated_board_P1.is_enough_SP_point(is_placement_P1, card_id)) continue;
            for (int status_id = (is_SP_attack ? 0 : -1); status_id < stage::card_status_size[card_id]; status_id++) {
              int now_index = choice_to_valid_actions_index(is_placement_P1, {card_id, status_id, is_SP_attack});
              assert(valid_actions[now_index].status_id == status_id);
              if (!simulated_board_P1.is_valid_placement_without_SP_point_validation(is_placement_P1, valid_actions[now_index])) continue;

              float now_UCB_score = UCB_score(W[now_index], N[now_index], n_parent);
              if (max_UCB_score < now_UCB_score) {
                max_UCB_score = now_UCB_score;
                chosen_index = now_index;
              }
            }
          }
        }
      }
    }
    assert(chosen_index_P1 != -1);
    assert(chosen_index_P2 != -1);

    // 盤面および手札の遷移
    if (is_redraw_phase) {
      if (chosen_index_P1 == 1) simulated_deck_P1.reset();
    } else {
      simulated_board_P1.put_both_cards_without_validation(valid_actions_P1[chosen_index_P1], valid_actions_P2[chosen_index_P2]);
      simulated_board_P2.put_both_cards_without_validation(valid_actions_P2[chosen_index_P2].swap_player(), valid_actions_P1[chosen_index_P1].swap_player());
      simulated_deck_P1.choose_card_by_card_id(valid_actions_P1[chosen_index_P1].card_id);
      simulated_deck_P2.choose_card_by_card_id(valid_actions_P2[chosen_index_P2].card_id);
    }

    // 未登録の子ノード（葉）に到達したら探索を終了して返却
    if (pos_map.find({now_pos, chosen_index_P1, chosen_index_P2}) == pos_map.end()) {
      return {now_pos, chosen_index_P1, chosen_index_P2, simulated_board_P1, simulated_board_P2, simulated_deck_P1, simulated_deck_P2};
    } else {
      now_pos = pos_map[{now_pos, chosen_index_P1, chosen_index_P2}];
    }
  }
}

template<class stage> void AI_ISMCTS<stage>::expansion(const int leaf_pos, const int leaf_index_P1, const int leaf_index_P2) {
  pos_map[{leaf_pos, leaf_index_P1, leaf_index_P2}] = W_P1.size();
  W_P1.emplace_back(std::vector<float>());
  N_P1.emplace_back(std::vector<int>());
  W_P2.emplace_back(std::vector<float>());
  N_P2.emplace_back(std::vector<int>());
  parent_pos.emplace_back(leaf_pos, leaf_index_P1, leaf_index_P2);
}

template<class stage> float AI_ISMCTS<stage>::evaluation(Board<stage> leaf_board_P1, Board<stage> leaf_board_P2, Deck leaf_deck_P1, Deck leaf_deck_P2) {
  assert(leaf_board_P1.get_current_turn() == leaf_board_P2.get_current_turn() &&
         leaf_board_P1.get_current_turn() == leaf_deck_P1.get_current_turn() &&
         leaf_board_P1.get_current_turn() == leaf_deck_P2.get_current_turn());

  // ターン12までevaluator（貪欲法等）を用いて高速ロールアウト
  while (leaf_board_P1.get_current_turn() <= Board<stage>::TURN_MAX) {
    Choice<stage> action_P1 = evaluator(leaf_board_P1, leaf_board_P2, leaf_deck_P1);
    Choice<stage> action_P2 = evaluator(leaf_board_P2, leaf_board_P1, leaf_deck_P2);
    leaf_board_P1.put_both_cards_without_validation(action_P1, action_P2.swap_player());
    leaf_board_P2.put_both_cards_without_validation(action_P2, action_P1.swap_player());
  }
  int square_diff = leaf_board_P1.square_count_P1() - leaf_board_P1.square_count_P2();
  return std::clamp(square_diff, -1, 1) + square_diff * diff_bonus;
}

template<class stage> void AI_ISMCTS<stage>::backup(const int leaf_pos, const int leaf_index_P1, const int leaf_index_P2, const float value_P1) {
  // 葉ノードの更新
  W_P1[leaf_pos][leaf_index_P1] += value_P1;
  N_P1[leaf_pos][leaf_index_P1]++;
  W_P2[leaf_pos][leaf_index_P2] += -value_P1;
  N_P2[leaf_pos][leaf_index_P2]++;

  // 親ノードへ遡って更新
  int pos = leaf_pos;
  while (pos != root_pos) {
    auto [new_pos, new_index_P1, new_index_P2] = parent_pos[pos];
    pos = new_pos;
    W_P1[pos][new_index_P1] += value_P1;
    N_P1[pos][new_index_P1]++;
    W_P2[pos][new_index_P2] += -value_P1;
    N_P2[pos][new_index_P2]++;
  }
}

template<class stage> void AI_ISMCTS<stage>::simulate() {
  auto [leaf_pos, leaf_index_P1, leaf_index_P2, leaf_board_P1, leaf_board_P2, leaf_deck_P1, leaf_deck_P2] = selection();
  if (leaf_board_P1.get_current_turn() <= Board<stage>::TURN_MAX) {
    expansion(leaf_pos, leaf_index_P1, leaf_index_P2);
  }
  float value_P1 = evaluation(leaf_board_P1, leaf_board_P2, leaf_deck_P1, leaf_deck_P2);
  backup(leaf_pos, leaf_index_P1, leaf_index_P2, value_P1);
}

template<class stage> void AI_ISMCTS<stage>::set_root(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) {
  assert(before_root_current_turn + 1 == root_current_turn);
  this->root_board_P1 = board_P1;
  this->root_board_P2 = board_P2;
  used_node_count = 0;

  deck_P1 = deck;
  // ターン1でredrawをしなかった場合、前回の探索木を引き継ぎ可能
  if (!did_redraw_deck && root_current_turn == 1) {
    assert((pos_map[{root_pos, 0, 0}] == 1 || pos_map[{root_pos, 0, 0}] == 2));
    root_pos = pos_map[{root_pos, 0, 0}];
    return;
  }

  // 木を新規リセット
  root_pos = 0;
  W_P1.clear(); W_P2.clear();
  N_P1.clear(); N_P2.clear();
  parent_pos.clear(); pos_map.clear();

  if (root_current_turn == 0) {
    // Redrawフェーズ用ノード (P1: 0=キープ, 1=引き直し / P2: 0=固定)
    W_P1.emplace_back(std::vector<float>(2));
    N_P1.emplace_back(std::vector<int>(2));
    W_P2.emplace_back(std::vector<float>(1));
    N_P2.emplace_back(std::vector<int>(1));
    parent_pos.emplace_back(-1, -1, -1);
  } else {
    expansion(-1, -1, -1);
  }
}

template<class stage> void AI_ISMCTS<stage>::set_deck_P1(const Deck &deck_P1) {
  this->deck_P1 = deck_P1;
  valid_actions_P1.clear();
  for (int card_id : deck_P1.get_deck()) {
    for (bool is_SP_attack : {false, true}) {
      for (int status_id = (is_SP_attack ? 0 : -1); status_id < stage::card_status_size[card_id]; status_id++) {
        valid_actions_P1.emplace_back(card_id, status_id, is_SP_attack);
      }
    }
  }
  int now_start_index = 0;
  for (int card_id : deck_P1.get_deck()) {
    for (bool is_SP_attack : {false, true}) {
      valid_actions_start_index_P1[card_id][is_SP_attack] = now_start_index;
      now_start_index += stage::card_status_size[card_id] + (is_SP_attack ? 0 : 1);
    }
  }
}

template<class stage> void AI_ISMCTS<stage>::set_deck_P2(const Deck &deck_P2) {
  this->deck_P2 = deck_P2;
  this->deck_P2.reset();
  valid_actions_P2.clear();
  for (int card_id : deck_P2.get_deck()) {
    for (bool is_SP_attack : {false, true}) {
      for (int status_id = (is_SP_attack ? 0 : -1); status_id < stage::card_status_size[card_id]; status_id++) {
        valid_actions_P2.emplace_back(card_id, status_id, is_SP_attack);
      }
    }
  }
  int now_start_index = 0;
  for (int card_id : deck_P2.get_deck()) {
    for (bool is_SP_attack : {false, true}) {
      valid_actions_start_index_P2[card_id][is_SP_attack] = now_start_index;
      now_start_index += stage::card_status_size[card_id] + (is_SP_attack ? 0 : 1);
    }
  }
}

template<class stage> bool AI_ISMCTS<stage>::redraw(const Deck &deck) {
  root_current_turn = 0;
  set_root(Board<stage>(), Board<stage>(), deck);
 
  for (int i = 0; i < num_simulations; i++) simulate();

  // カードを入れ替えた方（index 1）の探索訪問回数が多ければ引き直す
  bool do_redraw_deck = N_P1[root_pos][0] < N_P1[root_pos][1];
  did_redraw_deck = do_redraw_deck;
  before_root_current_turn = root_current_turn;

  if (logging) {
    std::cerr << "USED_NODE_COUNT:" << used_node_count << std::endl;
  }
  return do_redraw_deck;
}

template<class stage> Choice<stage> AI_ISMCTS<stage>::get_action(const Board<stage> &board_P1, const Board<stage> &board_P2, const Deck &deck) {
  root_current_turn = board_P1.get_current_turn();
  set_root(board_P1, board_P2, deck);

  for (int i = 0; i < num_simulations; i++) simulate();

  // ルートノードで最も訪問回数 N が多かった行動を選択
  int max_N = 0, chosen_action_pos = -1;
  for (size_t i = 0; i < N_P1[root_pos].size(); i++) {
    if (max_N < N_P1[root_pos][i]) {
      max_N = N_P1[root_pos][i];
      chosen_action_pos = (int)i;
    }
  }

  before_root_current_turn = root_current_turn;

  if (logging) {
    std::cerr << max_N << " " << valid_actions_P1[chosen_action_pos].card_id << " " 
              << W_P1[root_pos][chosen_action_pos] / N_P1[root_pos][chosen_action_pos] << std::endl;
    std::cerr << "USED_NODE_COUNT:" << used_node_count << std::endl;
  }

  return valid_actions_P1[chosen_action_pos];
}