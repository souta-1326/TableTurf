"""
starter_deck_learning.py: ナワバトラー深層強化学習（AlphaZero型自己対戦学習）メインスクリプト

パイプライン概要:
1. C++自己対戦プログラム (build/starter_deck_selfplay) をサブプロセスとして実行:
   - 最新モデルの性能評価 (testplay)
   - 自己対戦による探索データの収集 (selfplay)
2. 収集した局面データを PyTorch DataLoader 形式に変換
3. ニューラルネットワークの学習 (train_mps または train_cuda):
   - 方策損失: CrossEntropyLoss (行動選択・初手引き直し)
   - 価値損失: MSELoss (勝率予測 -1.0〜+1.0)
4. 更新されたモデルを TorchScript (.pt) 形式で保存し、次の自己対戦サイクルへ引き渡す
"""

import torch
from torch import nn,optim
import torch.nn.functional as F
import os
import time
import subprocess
import sys
import math
import pickle
from tqdm import tqdm
from network import network
from network.common import*
from network import datasets
from save_and_load import*

from torch.nn.parallel import DistributedDataParallel as DDP
import torch.distributed as dist
import torch.multiprocessing as mp
from torch.utils.data import DataLoader
from torch.utils.data.distributed import DistributedSampler

from config import*

loss_policy_action_weight = 1

def train_mps(load_model_path:str,save_model_path:str,learning_rate):
  global loss_policy_action_weight
  model = load_model(load_model_path)
  # define loss function and optimizer
  # loss_fn_policy_action = nn.KLDivLoss(reduction='batchmean')
  # loss_fn_policy_redraw = nn.KLDivLoss(reduction='batchmean')
  loss_fn_policy_action = nn.CrossEntropyLoss()
  loss_fn_policy_redraw = nn.CrossEntropyLoss()
  loss_fn_value = nn.MSELoss()
  optimizer = optim.SGD(model.parameters(),lr=learning_rate,weight_decay=1e-4)
  
  # create dataloader
  with open(dataset_path,"rb") as file:
    train_data = pickle.load(file)
  dataloader = DataLoader(train_data,batch_size=learning_batch_size,shuffle=True,pin_memory=True,num_workers=2)

  for _ in range(n_epochs):
    with tqdm(enumerate(dataloader),total=len(dataloader)) as pbar_loss:
      loss_policy_action_sum = 0
      loss_policy_redraw_sum = 0
      loss_value_sum = 0
      for i,(data,label_policy_action,label_policy_redraw,label_value) in pbar_loss:
        data = data.to(device)
        label_policy_action = label_policy_action.to(device)
        label_policy_redraw = label_policy_redraw.to(device)
        label_value = label_value.to(device)
        # initialize grad
        optimizer.zero_grad()
        # forward
        output_policy_action,output_policy_redraw,output_value = model(data)
        # compute loss
        loss_policy_action = loss_fn_policy_action(output_policy_action,label_policy_action)
        loss_policy_redraw = loss_fn_policy_redraw(output_policy_redraw,label_policy_redraw)
        loss_value = loss_fn_value(output_value,label_value)
        loss_policy_action_sum += loss_policy_action
        loss_policy_redraw_sum += loss_policy_redraw
        loss_value_sum += loss_value
        # backward
        (loss_policy_action*loss_policy_action_weight*0.25+loss_policy_redraw+loss_value).backward()
        # update parameters
        optimizer.step()
      print(f"loss_policy_action:{loss_policy_action_sum/len(pbar_loss):.6f}")
      print(f"loss_policy_redraw:{loss_policy_redraw_sum/len(pbar_loss):.6f}")
      print(f"loss_value:{loss_value_sum/len(pbar_loss):.3f}")
      loss_policy_action_weight = float(loss_value_sum/loss_policy_action_sum)
  
  save_model(model,save_model_path)
  

def train_cuda(load_model_path:str,save_model_path:str,gpu_id:int,learning_rate:float):
  # load model
  model = load_model(load_model_path).to(gpu_id)
  # define loss function and optimizer
  loss_fn_policy_action = nn.KLDivLoss(reduction='batchmean')
  loss_fn_policy_redraw = nn.KLDivLoss(reduction='batchmean')
  loss_fn_value = nn.MSELoss()
  optimizer = optim.SGD(model.parameters(),lr=learning_rate,weight_decay=1e-4)
  # create dataloader
  with open(dataset_path,"rb") as file:
    train_data = pickle.load(file)
  num_cpus_per_gpu = num_cpus//num_gpus
  dataloader = DataLoader(train_data,batch_size=learning_batch_size,shuffle=True,num_workers=num_cpus_per_gpu,pin_memory=True)

  scaler = torch.cuda.amp.GradScaler()
  for _ in range(n_epochs):
    with tqdm(enumerate(dataloader),total=len(dataloader)) as pbar_loss:
      for i,(data,label_policy_action,label_policy_redraw,label_value) in pbar_loss:
        data = data.to(gpu_id)
        label_policy_action = label_policy_action.to(gpu_id)
        label_policy_redraw = label_policy_redraw.to(gpu_id)
        label_value = label_value.to(gpu_id)
        # initialize grad
        optimizer.zero_grad()
        with torch.autocast(device_type=device):
          # forward
          output_policy_action,output_policy_redraw,output_value = model(data)
          # compute loss
          loss_policy_action = loss_fn_policy_action(F.log_softmax(output_policy_action,dim=1),label_policy_action)
          loss_policy_redraw = loss_fn_policy_redraw(F.log_softmax(output_policy_redraw,dim=1),label_policy_redraw)
          loss_value = loss_fn_value(output_value,label_value)
        # backward
        scaler.scale(loss_policy_action+loss_policy_redraw+loss_value).backward()
        # update parameters
        scaler.step(optimizer)
        # update the scaler
        scaler.update()
        if i==0:
          print(f"loss_policy_action:{loss_policy_action:.6f}")
          print(f"loss_policy_redraw:{loss_policy_redraw:.6f}")
          print(f"loss_value:{loss_value:.3f}")
  
  # update current model
  save_model(model,save_model_path)

def atomic_pickle_dump(obj, path:str):
  """一時ファイルへ書き込み後に置換することで、中断時のファイル破損を防止する"""
  tmp_path = f"{path}.tmp.{os.getpid()}"
  with open(tmp_path, "wb") as file:
    pickle.dump(obj, file)
    file.flush()
    os.fsync(file.fileno())
  os.replace(tmp_path, path)

# DistributedDataParallel
def train_DDP(rank,load_model_path:str,save_model_path:str,learning_rate):
  # create default process group
  dist.init_process_group("nccl",rank=rank,world_size=num_gpus)
  try:
    torch.cuda.set_device(rank)
    # 対象ランクのGPUへ直接ロード（全rankがGPU0へ同時ロードする競合・メモリ圧迫を防止）
    model = load_model(load_model_path, map_device=f"cuda:{rank}")
    # construct DDP model
    model_DDP = DDP(model,device_ids=[rank])
    # define loss function and optimizer
    loss_fn_policy_action = nn.KLDivLoss(reduction='batchmean')
    loss_fn_policy_redraw = nn.KLDivLoss(reduction='batchmean')
    loss_fn_value = nn.MSELoss()
    optimizer = optim.SGD(model_DDP.parameters(),lr=learning_rate,weight_decay=1e-4)
    # create dataloader
    with open(dataset_path,"rb") as file:
      train_data = pickle.load(file)
    sampler = DistributedSampler(dataset=train_data,num_replicas=num_gpus,rank=rank,shuffle=True)
    dataloader = DataLoader(train_data,batch_size=learning_batch_size,sampler=sampler,num_workers=1,pin_memory=True)

    scaler = torch.cuda.amp.GradScaler()
    for epoch_id in range(n_epochs):
      sampler.set_epoch(epoch_id)
      with tqdm(enumerate(dataloader),total=len(dataloader),disable=(rank!=0)) as pbar_loss:
        for i,(data,label_policy_action,label_policy_redraw,label_value) in pbar_loss:
          data = data.to(rank)
          label_policy_action = label_policy_action.to(rank)
          label_policy_redraw = label_policy_redraw.to(rank)
          label_value = label_value.to(rank)
          # initialize grad
          optimizer.zero_grad()
          with torch.autocast(device_type=device):
            # forward
            output_policy_action,output_policy_redraw,output_value = model_DDP(data)
            # compute loss
            loss_policy_action = loss_fn_policy_action(F.log_softmax(output_policy_action,dim=1),label_policy_action)
            loss_policy_redraw = loss_fn_policy_redraw(F.log_softmax(output_policy_redraw,dim=1),label_policy_redraw)
            loss_value = loss_fn_value(output_value,label_value)
          # backward
          scaler.scale(loss_policy_action+loss_policy_redraw+loss_value).backward()
          # update parameters
          scaler.step(optimizer)
          # update the scaler
          scaler.update()
          if rank==0 and i==0:
            print(f"loss_policy_action:{loss_policy_action:.6f}")
            print(f"loss_policy_redraw:{loss_policy_redraw:.6f}")
            print(f"loss_value:{loss_value:.3f}")
    
    dist.barrier()
    # update current model
    if rank == 0:
      # model_DDP.moduleとしないとバグるらしい
      save_model(model_DDP.module,save_model_path)
  finally:
    dist.destroy_process_group()

def main(current_model_path:str):
  create_new_files(current_model_path)
  with open(dataset_path,"rb") as file:
    train_data = pickle.load(file)
  with open(step_count_path,"rb") as file:
    step_count = pickle.load(file)

  # training loop
  while True:
    # C++用のモデル(policyとvalueが一体化)を作成
    create_model_cpp(current_model_path)

    # testplay & selfplay を開始
    # num_cpus_for_selfplay = num_cpus*(num_gpus-1)//num_gpus selfplayと学習を同時に行うときはこれ
    # num_gpus_for_selfplay = num_gpus-1 selfplayと学習を同時に行うときはこれ
    num_cpus_for_selfplay = num_cpus
    num_gpus_for_selfplay = num_gpus
    command = f"{starter_deck_selfplay_program} {num_cpus_for_selfplay} {num_gpus_for_selfplay} {device} {num_games_in_parallel} {num_games_in_selfplay} {num_games_in_testplay} {buffer_size} {PV_ISMCTS_num_simulations} {simple_ISMCTS_num_simulations} {diff_bonus} {dirichlet_alpha} {eps} {model_cpp_path} {data_path} {log_path}"
    print(command)
    proc = subprocess.Popen(command,shell=True)

    # selfplay が終了
    proc.wait()
    assert proc.returncode == 0
    print("selfplay done")

    # train_dataに selfplay で得られたデータを追加（アトミック保存）
    train_data.add(data_path,buffer_size)
    atomic_pickle_dump(train_data,dataset_path)

    # GPUで学習
    print("dataset size:",len(train_data))
    print("step count:",step_count)
    learning_rate = get_learning_rate(step_count)

    # update network
    if len(train_data) == 0:
      print("train_data is empty, so skip learning")
    else:
      start_learn_time = time.time()
      save_model_path = generate_model_path()
      if device=="cuda":
        # mp.spawn(train_DDP,args=(current_model_path,save_model_path,learning_rate),nprocs=num_gpus,join=True)
        # learning_gpu_id = num_gpus-1 selfplayと学習を同時に行うときはこれ
        learning_gpu_id = 0
        train_cuda(current_model_path,save_model_path,learning_gpu_id,learning_rate)
        torch.cuda.synchronize()
      else:
        train_mps(current_model_path,save_model_path,learning_rate)
        torch.mps.synchronize()
      end_learn_time = time.time()

      current_model_path = save_model_path
      step_count += n_epochs*math.ceil(len(train_data)/learning_batch_size)
      atomic_pickle_dump(step_count,step_count_path)
      with open(log_path,"a") as log_f:
        print(f"learn time: {end_learn_time-start_learn_time:.3f}",file=log_f)

  
if __name__ == "__main__":
  args = sys.argv
  current_model_path = generate_model_path()
  if len(args) >= 2:
    current_model_path = args[1]
  main(current_model_path)