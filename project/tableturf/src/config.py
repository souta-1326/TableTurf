"""
config.py: 実行環境設定ローダー
environment に応じてローカルMac用 (config_local), Google Colab用 (config_colab), ABCIスパコン用 (config_abci) を切り替えます。
"""
environment = "mac"

if environment == "mac":
  from config_local import*
elif environment == "colab":
  from config_colab import*
elif environment == "abci":
  from config_abci import*