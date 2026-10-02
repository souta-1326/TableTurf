"""
config_local.py: ローカルMac環境用設定ファイル (Apple Silicon MPS 対応)
"""
import os

num_cpus = 1
num_gpus = 1
device = "mps" # Apple Silicon Metal Performance Shaders

n_blocks = 3   # ローカル検証用の軽量ResNetブロック数

model_cpp_path = "model/model_cpp.pt"
save_drive_dir_path = None # 末尾は'/'
data_path = "data/selfplay_data_4.txt"
dataset_path = "data/dataset_4.pickle"
step_count_path = "data/step_count_4.pickle"
log_path = "log/log_4.txt"

starter_deck_selfplay_program = "build/starter_deck_selfplay"

#for DDP
os.environ["MASTER_ADDR"] = "localhost"
os.environ["MASTER_PORT"] = "50000"

PV_ISMCTS_num_simulations = 500
simple_ISMCTS_num_simulations = 500
dirichlet_alpha = 0.15
eps = 0.25
diff_bonus = 0.0001

num_games_overall = 320*30
num_games_in_selfplay = 320
num_games_in_parallel = 4
num_games_in_testplay = 32
buffer_size = 500000

learning_batch_size = 64
n_epochs = 5
lr_schedule = [(0,0.02),(300000,0.002),(500000,0.0002)]
def get_learning_rate(step_count:int):
  learning_rate = -1
  for schedule_step_count,schedule_learning_rate in lr_schedule:
    if step_count >= schedule_step_count:
      learning_rate = schedule_learning_rate
    else:
      break
  assert learning_rate != -1
  print(f"learning rate: {learning_rate}")
  return learning_rate
