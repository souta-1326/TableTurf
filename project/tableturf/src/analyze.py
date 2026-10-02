"""
analyze.py: 学習ログの勝率推移可視化スクリプト

log/log_{file_id}.txt に記録された各反復（ループ）のテストプレイ勝率（-1.0〜+1.0）を抽出し、
ループ数に対する推移グラフを生成して result_graph/{file_id}.png に保存・表示します。
"""

import matplotlib.pyplot as plt
import numpy as np
from matplotlib import rcParams

# 日本語フォント設定
rcParams['font.family'] = 'sans-serif'
rcParams['font.sans-serif'] = ['Hiragino Maru Gothic Pro', 'Yu Gothic', 'MS Gothic']

# log_0.txt 〜 log_6.txt の各実験ログを走査
for file_id in range(7):
  num_games = 16 if file_id == 0 else 32
  y = []
  s_time, s_cnt, l_time, l_cnt = 0, 0, 0, 0
  try:
    with open(f"log/log_{file_id}.txt") as f:
      for s in f.readlines():
        if s.startswith("Testplay"):
          # "Testplay <win_rate>" 形式の行から勝率（-1〜1）を取得
          _, win_rate = s.split()
          win_rate = int(float(win_rate) * 16) / 16
          y.append(win_rate)
  except FileNotFoundError:
    continue

  if not y:
    continue

  x = list(range(len(y)))
  plt.plot(x, y)
  plt.grid(True)
  plt.ylim(-1.1, 1.1)
  plt.ylabel("勝率 (-1~1)")
  plt.xlabel("ループ数")
  plt.tick_params(axis='x', width=1)
  plt.savefig(f"result_graph/{file_id}.png")
  plt.show()