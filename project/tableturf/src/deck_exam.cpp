/**
 * @file deck_exam.cpp
 * @brief 生成されたデッキ群の性能評価を行うMPI並列プログラム
 * 
 * MAP-Elites等で出力されたデッキファイル (in_file) を読み込み、
 * 代表デッキセット (test_deckset) との対戦を多数並列実行して勝率を算出し、結果 (out_file) に出力します。
 * 
 * 実行引数:
 * argv[1]: 評価するデッキ数 (N_deck)
 * argv[2]: 1デッキあたりの対戦ゲーム数 (num_games)
 * argv[3]: 1プロセスあたりのスレッド数 (num_threads)
 * argv[4]: ISMCTSシミュレーション回数 (num_simulations)
 * argv[5]: 入力デッキファイルパス (in_file)
 * argv[6]: 出力先ファイルパス (out_file)
 */
#include <iostream>
#include <limits>
#include <vector>
#include <string>
#include <fstream>
#include <mpi.h>
#include "deck_database.hpp"
#include "testplay2.hpp"
int main(int argc,char* argv[]){
  // MPI通信はメインスレッドのみで行うため MPI_THREAD_FUNNELED 以上を要求
  int mpi_thread_limit;
  MPI_Init_thread(&argc,&argv,MPI_THREAD_FUNNELED,&mpi_thread_limit);
  assert(mpi_thread_limit >= MPI_THREAD_FUNNELED);
  int n_procs,rank;
  MPI_Comm_size(MPI_COMM_WORLD,&n_procs);
  MPI_Comm_rank(MPI_COMM_WORLD,&rank);

  assert(argc >= 7);
  int N_deck = atoi(argv[1]);
  int num_games = atoi(argv[2]);
  int num_threads = atoi(argv[3]);
  int num_simulations = atoi(argv[4]);
  std::string in_file = argv[5];
  std::string out_file = argv[6];
  float diff_bonus = 0.001;
  assert(num_games % test_deckset.size() == 0);
  int num_games_each_opponent_deck = num_games / test_deckset.size();
  std::vector<Deck> deck_P2s;
  for(const Deck &opponent_deck:test_deckset){
    for(int i=0;i<num_games_each_opponent_deck;i++) deck_P2s.emplace_back(opponent_deck);
  }
  std::ifstream fin(in_file);
  using stage = Main_Street;
  Initializer initializer;
  std::vector<float> win_rates(N_deck, 0.0f);
  std::vector<MPI_Request> requests(N_deck, MPI_REQUEST_NULL);
  if(rank == 0){
    for(int i=0;i<N_deck;i++){
      if(i%n_procs == 0) continue; // rank 0 の担当分は自己送信せず直接代入する
      // 同一送信元からは i の昇順に送信されるため、MPIのFIFO保証によりタグ0固定でMPI_TAG_UB超過を防止
      MPI_Irecv(&win_rates[i],1,MPI_FLOAT,i%n_procs,0,MPI_COMM_WORLD,&requests[i]);
    }
  }
  for(int i=0;i<N_deck;i++){
    std::vector<int> card_id_in_deck(Deck::N_CARD_IN_DECK);
    fin.ignore(std::numeric_limits<std::streamsize>::max(), ':');
    for(int j=0;j<Deck::N_CARD_IN_DECK;j++) fin >> card_id_in_deck[j];

    if(i%n_procs != rank) continue;
    std::vector<Deck> deck_P1s(num_games,card_id_in_deck);
    float win_rate = testplay2<stage>(num_games,num_threads,num_simulations,diff_bonus,deck_P1s,deck_P2s,0.0);
    if(rank == 0){
      win_rates[i] = win_rate;
    }
    else{
      MPI_Send(&win_rate,1,MPI_FLOAT,0,0,MPI_COMM_WORLD);
    }
  }
  if(rank == 0){
    if(N_deck > 0){
      MPI_Waitall(N_deck,requests.data(),MPI_STATUSES_IGNORE);
    }
    std::ofstream fout(out_file);
    float sum_win_rate = 0;
    for(int i=0;i<N_deck;i++){
      sum_win_rate += win_rates[i];
      fout << win_rates[i] << std::endl;
    }
    fout << "sum:" << sum_win_rate << std::endl;
    fout << "avg:" << sum_win_rate/N_deck << std::endl;
  }
  MPI_Finalize();
}
//mpirun -np 8 build/deck_exam 16 32 4 500 data/elites_500_5000.txt data/test_exam.txt
//23:25:25
//23:28:231
//23:29:12
//23:38:23
//23:44:40