#pragma once
#include <mpi.h>
#include <algorithm>
#include <array>
#include <cassert>
#include <iostream>
#include <string>
#include <type_traits>
#include <vector>
#include "deck.hpp"
#include "map_elites.hpp"

/**
 * @brief MPI（Message Passing Interface）を用いた並列分散MAP-Elitesクラス
 *
 * マスタープロセス（Rank 0, instance 0）が個体の生成・アーカイブ管理を担当し、
 * 各ワーカ（他スレッド・他プロセス）がISMCTSによる対戦勝率評価を分散並列実行します。
 * MPI_Waitany によるイベント駆動待機と instance_id ベースのタグ設計により、
 * ビジーウェイトによるロック飢餓および MPI_TAG_UB 超過を防いでいます。
 */
template<class Individual,class Feature1,class Feature2,class Fitness>
class MAP_Elites_Parallel{
  static_assert(std::is_same<Individual,Deck>::value);
  static_assert(std::is_same<Feature1,float>::value);
  static_assert(std::is_same<Feature2,float>::value);
  static_assert(std::is_same<Fitness,float>::value);

  int n_procs; // プロセス数
  int n_instances_each_proc; // 1プロセスあたりのインスタンス(Fitness値評価スレッド)数
  std::vector<std::vector<short>> is_available_instance; // iプロセス目のjインスタンスを利用するか

  MAP_Elites<Individual,Feature1,Feature2,Fitness> map_elites;

 public:
  static constexpr int FINISHER_CARD_ID = -333;
  static constexpr float FINISHER_VALUE = -333.0f;
  static constexpr int RESULT_TAG_OFFSET = 10000;

  //マスター
  MAP_Elites_Parallel(
  int n_procs,int n_instances_each_proc,std::vector<std::vector<short>> &is_available_instance,
  int N,int G,int min_size,int max_size,int remap_frequency,
  Individual(*get_random_individual)(),Individual(*mutate)(const Individual&),std::tuple<Feature1,Feature2,Fitness>(*get_features_and_fitness)(const Individual&)):
  n_procs(n_procs),n_instances_each_proc(n_instances_each_proc),is_available_instance(is_available_instance),
  map_elites(N,G,min_size,max_size,remap_frequency,get_random_individual,mutate,get_features_and_fitness){
    map_elites.all_individuals.reserve(map_elites.N);
  }
  //MAP_Elitesをstep_count回進める
  void steps(const int step_count,const int write_interval,const std::string file_name,const bool overwrite = false);
};

template<class Individual,class Feature1,class Feature2,class Fitness>
void MAP_Elites_Parallel<Individual,Feature1,Feature2,Fitness>::steps(const int step_count,const int write_interval,const std::string file_name,const bool overwrite){
  struct WorkerSlot {
    int proc;
    int instance_id;
    bool is_exit = false;
    std::array<float, 3> receiver = {0.0f, 0.0f, 0.0f};
    Deck evaluated_deck;
  };

  std::vector<WorkerSlot> workers;
  for(int i=0;i<n_procs;i++){
    for(int j=0;j<n_instances_each_proc;j++){
      if(is_available_instance[i][j]){
        workers.push_back({i, j, false, {0.0f, 0.0f, 0.0f}, Deck()});
      }
    }
  }
  assert(!workers.empty());

  int run_or_finish_step_count = 0;//評価中か評価が終わっている個体生成数
  int finish_step_count = 0;//評価が終わっている個体生成数
  std::vector<MPI_Request> requests(workers.size(), MPI_REQUEST_NULL);

  auto dispatch = [&](size_t worker_idx) {
    WorkerSlot &w = workers[worker_idx];
    // 先に結果受信用の非同期 Irecv を貼ってから送信する（タグは送信元ランクと組で一意な instance_id ベース）
    MPI_Irecv(w.receiver.data(), 3, MPI_FLOAT, w.proc, RESULT_TAG_OFFSET + w.instance_id, MPI_COMM_WORLD, &requests[worker_idx]);

    if(run_or_finish_step_count < step_count){
      w.evaluated_deck = map_elites.generate_new_individual();
      std::vector<int> card_id_in_deck = w.evaluated_deck.get_deck();
      MPI_Send(card_id_in_deck.data(), Deck::N_CARD_IN_DECK, MPI_INT, w.proc, w.instance_id, MPI_COMM_WORLD);
      run_or_finish_step_count++;
    }
    else{
      std::vector<int> finisher(Deck::N_CARD_IN_DECK, FINISHER_CARD_ID);
      MPI_Send(finisher.data(), Deck::N_CARD_IN_DECK, MPI_INT, w.proc, w.instance_id, MPI_COMM_WORLD);
      w.is_exit = true;
    }
  };

  // 全利用可能ワーカーへ初回タスク（または step_count==0 なら終了命令）を送信
  for(size_t k=0;k<workers.size();k++){
    dispatch(k);
  }

  // MPI_Waitany によるイベント駆動ループ（CPUビジーウェイトとMPI内部ロック飢餓を回避）
  while(true){
    int completed_idx = MPI_UNDEFINED;
    MPI_Waitany(static_cast<int>(requests.size()), requests.data(), &completed_idx, MPI_STATUS_IGNORE);
    if(completed_idx == MPI_UNDEFINED) break;

    WorkerSlot &w = workers[completed_idx];
    if(w.is_exit){
      // ワーカーからの終了確認報告を検証
      assert(w.receiver[0] == FINISHER_VALUE && w.receiver[1] == FINISHER_VALUE && w.receiver[2] == FINISHER_VALUE);
      continue;
    }

    const Feature1 feature1 = w.receiver[0];
    const Feature2 feature2 = w.receiver[1];
    const Fitness fitness = w.receiver[2];
    std::cerr << "Recv:" << w.proc << " " << w.instance_id << ":";
    for(int card_id:w.evaluated_deck.get_deck()) std::cerr << card_id << " ";
    std::cerr << ":" << feature1 << " " << feature2 << " " << fitness << std::endl;

    // map_elitesの方でアーカイブを更新
    map_elites.process_evaluated_individual(w.evaluated_deck, feature1, feature2, fitness);

    finish_step_count++;
    if(write_interval > 0 && finish_step_count % write_interval == 0){
      map_elites.write_elites(file_name, overwrite);
    }

    // 次の評価個体または終了命令を送信
    dispatch(static_cast<size_t>(completed_idx));
  }
}

template<class Individual,class Feature1,class Feature2,class Fitness>
class MAP_Elites_Instance{
  static_assert(std::is_same<Individual,Deck>::value);
  static_assert(std::is_same<Feature1,float>::value);
  static_assert(std::is_same<Feature2,float>::value);
  static_assert(std::is_same<Fitness,float>::value);

  int n_instances_each_proc,master_rank,rank,instance_id;
  std::tuple<Feature1,Feature2,Fitness>(*get_features_and_fitness)(const Individual&);
 public:
  MAP_Elites_Instance
  (int n_instances_each_proc,int master_rank,int rank,int instance_id,
  std::tuple<Feature1,Feature2,Fitness>(*get_features_and_fitness)(const Individual&)):
  n_instances_each_proc(n_instances_each_proc),master_rank(master_rank),rank(rank),instance_id(instance_id),
  get_features_and_fitness(get_features_and_fitness){}
  //MAP_Elites_Parallelのリクエストに応じる
  void steps();
};

template<class Individual,class Feature1,class Feature2,class Fitness>
void MAP_Elites_Instance<Individual,Feature1,Feature2,Fitness>::steps(){
  using Parallel = MAP_Elites_Parallel<Individual,Feature1,Feature2,Fitness>;
  const int result_tag = Parallel::RESULT_TAG_OFFSET + instance_id;

  while(true){
    std::vector<int> card_id_in_deck(Deck::N_CARD_IN_DECK);
    MPI_Recv(card_id_in_deck.data(), Deck::N_CARD_IN_DECK, MPI_INT, master_rank, instance_id, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
    
    std::array<float, 3> sender = {0.0f, 0.0f, 0.0f};
    
    // 終了命令が来たら、終了報告を返してループを抜ける
    if(card_id_in_deck[0] == Parallel::FINISHER_CARD_ID){
      sender.fill(Parallel::FINISHER_VALUE);
      MPI_Send(sender.data(), 3, MPI_FLOAT, master_rank, result_tag, MPI_COMM_WORLD);
      break;
    }
    // そうでない場合、featureとfitnessを評価して返送
    else{
      auto [feature1,feature2,fitness] = get_features_and_fitness(Deck(card_id_in_deck));
      sender[0] = feature1;
      sender[1] = feature2;
      sender[2] = fitness;
      MPI_Send(sender.data(), 3, MPI_FLOAT, master_rank, result_tag, MPI_COMM_WORLD);
    }
  }
}
