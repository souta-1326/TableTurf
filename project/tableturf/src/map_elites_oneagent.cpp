/**
 * @file map_elites_oneagent.cpp
 * @brief MAP-Elitesを用いた高品質・多様デッキ自動生成プログラム (MPI並列実行)
 * 
 * 2次元特徴空間:
 * - Feature 1: デッキ内カードのマス数（塗り面積）の平均値
 * - Feature 2: デッキ内カードのマス数の分散
 * - Fitness: 代表デッキ群 (test_deckset) とのISMCTS並列対戦による平均勝率
 */
#include <omp.h>
#include <mpi.h>
#include <algorithm>
#include <cassert>
#include <iostream>
#include <string>
#include <thread>
#include <tuple>
#include <vector>
#include "card_database.hpp"
#include "deck_database.hpp"
#include "map_elites_parallel.hpp"
#include "map_elites_function.hpp"
#include "xorshift64.hpp"
#include "testplay2.hpp"
using stage = Main_Street;
using Feature1 = float;
using Feature2 = float;
using Fitness = float;
int n_procs,num_cpus_each_proc,rank,n_instances_each_proc;
int N,G,min_size,max_size,remap_frequency,write_interval;
int num_games_each_evaluation,ISMCTS_num_simulations;
std::string elites_file_name;
float diff_bonus = 0.001;
template<class stage> std::tuple<Feature1,Feature2,Fitness> get_features_and_fitness(const Deck &deck){
  //feature1 カードのマス数の平均
  std::vector<int> card_id_in_deck = deck.get_deck();
  int sum_n_square = 0;
  for(int card_id:card_id_in_deck) sum_n_square += cards[card_id].N_SQUARE;
  float feature1 = float(sum_n_square)/Deck::N_CARD_IN_DECK;

  //feature2 カードのマス数の分散
  int sum_n_square_pow2 = 0;
  for(int card_id:card_id_in_deck) sum_n_square_pow2 += cards[card_id].N_SQUARE*cards[card_id].N_SQUARE;
  float feature2 = (float(sum_n_square_pow2)/Deck::N_CARD_IN_DECK)-feature1*feature1;

  //fitness 勝率
  std::vector<Deck> deck_P1s(num_games_each_evaluation,deck);
  int opponent_deckset_size = test_deckset.size();
  assert(num_games_each_evaluation % opponent_deckset_size == 0);
  int num_games_each_opponent_deck = num_games_each_evaluation / opponent_deckset_size;
  std::vector<Deck> deck_P2s;
  for(const Deck &opponent_deck:test_deckset){
    for(int i=0;i<num_games_each_opponent_deck;i++) deck_P2s.emplace_back(opponent_deck);
  }
  int num_threads = std::max(1, num_cpus_each_proc / n_instances_each_proc);
  float fitness = testplay2<stage>(num_games_each_evaluation,num_threads,ISMCTS_num_simulations,diff_bonus,deck_P1s,deck_P2s);

  return {feature1,feature2,fitness};
}
//argv - num_cpus_each_proc n_instances_each_proc N G min_size max_size remap_frequency write_interval num_games_each_evaluation ISMCTS_num_simulations elites_file_name
int main(int argc,char* argv[]){
  //MPI初期化
  int mpi_thread_limit;
  MPI_Init_thread(&argc,&argv,MPI_THREAD_MULTIPLE,&mpi_thread_limit);
  MPI_Comm_size(MPI_COMM_WORLD,&n_procs);
  MPI_Comm_rank(MPI_COMM_WORLD,&rank);
  assert(argc >= 12);
  num_cpus_each_proc = atoi(argv[1]);
  n_instances_each_proc = atoi(argv[2]);
  N = atoi(argv[3]);
  G = atoi(argv[4]);
  min_size = atoi(argv[5]);
  max_size = atoi(argv[6]);
  remap_frequency = atoi(argv[7]);
  write_interval = atoi(argv[8]);
  num_games_each_evaluation = atoi(argv[9]);
  ISMCTS_num_simulations = atoi(argv[10]);
  elites_file_name = argv[11];

  assert(n_instances_each_proc >= 1);
  // 複数インスタンス並列時は MPI_THREAD_MULTIPLE、1インスタンス時は MPI_THREAD_FUNNELED 以上が必要
  const int required_mpi_thread = (n_instances_each_proc > 1 ? MPI_THREAD_MULTIPLE : MPI_THREAD_FUNNELED);
  assert(mpi_thread_limit >= required_mpi_thread);
  assert(!(n_procs == 1 && n_instances_each_proc == 1)); // マスター以外に最低1ワーカーが必要

  Initializer initializer;
  std::vector<std::vector<short>> is_available_instance(n_procs,std::vector<short>(n_instances_each_proc,true));
  is_available_instance[0][0] = false;

  auto run_instance = [&](int instance_id){
    if(rank == 0 && instance_id == 0){
      MAP_Elites_Parallel<Deck,float,float,float> map_elites_p
      (n_procs,n_instances_each_proc,is_available_instance,N,G,min_size,max_size,remap_frequency,get_random_individual,mutate,get_features_and_fitness<stage>);
      map_elites_p.steps(N,write_interval,elites_file_name);
    }
    else{
      MAP_Elites_Instance<Deck,float,float,float> map_elites_i(n_instances_each_proc,0,rank,instance_id,get_features_and_fitness<stage>);
      map_elites_i.steps();
    }
  };

  // 非推奨の omp_set_nested(1) を避け、std::thread で厳密に n_instances_each_proc インスタンスを起動してMPIデッドロックを防止
  std::vector<std::thread> instance_threads;
  instance_threads.reserve(n_instances_each_proc - 1);
  for(int instance_id = 1; instance_id < n_instances_each_proc; instance_id++){
    instance_threads.emplace_back(run_instance, instance_id);
  }
  run_instance(0);
  for(auto &t : instance_threads) t.join();

  MPI_Finalize();
}
//local:mpirun -np 1 build/test_map_elites 8 2 10000 100 100 2500 80 10000 data/elites.txt
//ABCI:mpirun -np 1 build/test_map_elites 20 5 10000 100 2 20 100 2500 80 5000 data/elites.txt
//mpirun -np 1 build/test_map_elites 20 5 500 10 10 25 8 500 data/elites.txt
//1:13:00
//4:31:37
//mpirun -np 2 build/test_map_elites 40 10 500 10 2 5 25 500 80 5000 data/elites_interactive.txt
//mpirun -np 10 build/test_map_elites 8 1 5000 50 2 20 100 2500 80 5000 data/elites_interactive.txt
//2:31:00
//mpirun -np 20 build/test_map_elites 4 1 5000 50 2 20 100 2500 80 5000 data/elites_interactive.txt
//mpirun -np 5 build/test_map_elites 4 1 5000 50 2 20 100 2500 80 5000 data/elites_interactive.txt
//mpirun -hostfile $SGE_JOB_HOSTLIST -np 50 -map-by ppr:10:node build/test_map_elites 4 1 5000 50 2 20 100 2500 8 500 data/elites_interactive.txt
//killall test_map_elites