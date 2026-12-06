# GenAI declaration: written with Claude (Anthropic) for the SEH500 project.
"""Why a neural network? Compare it with decision trees and tree ensembles, and
test whether a time-series model (past hours as extra inputs) would help.

Usage: python compare_trees.py <folder with h_<station>_<year>_<month>.csv files>

Same data, features and year split as train_export.py: train 2014-2022,
test 2024-2025. Every model gets the same 7 inputs.

Metrics on the test years:
  MAE           average error of the expected gap, in C
  false alarms  % of normal hours flagged as hot spots (expected gap too low by > 1.5 C)
  size          numbers the board would have to store
"""
import glob
import os
import sys

import numpy as np
import pandas as pd
from sklearn.ensemble import HistGradientBoostingRegressor, RandomForestRegressor
from sklearn.neural_network import MLPRegressor
from sklearn.tree import DecisionTreeRegressor

DATA = sys.argv[1]
COLS = {"Date/Time (LST)": "time", "Temp (°C)": "temp", "Rel Hum (%)": "rh", "Wind Spd (km/h)": "wind"}


def load(station_id):
    files = sorted(glob.glob(os.path.join(DATA, f"h_{station_id}_*.csv")))
    df = pd.concat(pd.read_csv(f, encoding="utf-8-sig", usecols=list(COLS)) for f in files)
    df = df.rename(columns=COLS)
    df["time"] = pd.to_datetime(df["time"])
    return df.set_index("time").sort_index()


df = load(51459).join(load(31688), lsuffix="_p", rsuffix="_d", how="inner")
df = df[~df.index.duplicated()]
df["gap"] = df["temp_d"] - df["temp_p"]

# Time-series extras (the past few hours), taken on a complete hourly index so
# shift(1) really means "one hour earlier".
full = df.reindex(pd.date_range(df.index.min(), df.index.max(), freq="h"))
df["dtemp1"] = (full["temp_p"] - full["temp_p"].shift(1)).reindex(df.index)   # Pearson change, last hour
df["dtemp3"] = (full["temp_p"] - full["temp_p"].shift(3)).reindex(df.index)   # Pearson change, last 3 h
df["wind3"] = full["wind_p"].rolling(3).mean().reindex(df.index)              # wind, 3 h average
df["gap_prev"] = full["gap"].shift(1).reindex(df.index)                       # the block's own gap, 1 h ago

df = df.dropna(subset=["temp_p", "temp_d", "rh_p", "wind_p", "dtemp1", "dtemp3", "wind3", "gap_prev"])
hour, doy, yr = df.index.hour.values, df.index.dayofyear.values, df.index.year.values
base = np.column_stack([df["temp_p"], df["rh_p"], df["wind_p"],
                        np.sin(2 * np.pi * hour / 24), np.cos(2 * np.pi * hour / 24),
                        np.sin(2 * np.pi * doy / 365), np.cos(2 * np.pi * doy / 365)])
y = df["gap"].values
tr, te = yr <= 2022, yr >= 2024
print(f"hours with complete history: train {tr.sum()}, test {te.sum()}\n")


def scale(X):
    mu, sd = X[tr].mean(0), X[tr].std(0)
    return np.clip((X - mu) / sd, -4, 4)


ymu, ysd = y[tr].mean(), y[tr].std()


def nn(X, layers=(16, 8)):
    Xs = scale(X)
    m = MLPRegressor(hidden_layer_sizes=layers, activation="relu", early_stopping=True,
                     max_iter=300, random_state=0).fit(Xs[tr], (y[tr] - ymu) / ysd)
    size = sum(w.size for w in m.coefs_) + sum(b.size for b in m.intercepts_)
    return m.predict(Xs[te]) * ysd + ymu, size


def tree_nodes(t):
    # each node: feature, threshold, left, right, value -> count 5 numbers per node
    return t.tree_.node_count * 5


def report(name, pred, size):
    err = pred - y[te]
    print(f"{name:42s} MAE {np.abs(err).mean():5.3f} C   false alarms {(err < -1.5).mean() * 100:4.1f} %"
          f"   size {size:>9,} numbers")


print("=== 1. Network vs trees (same 7 inputs) ===")
report("Neural network 7-16-8-1 (on the board)", *nn(base))
for depth in (4, 6, 8, 10, 12, None):
    t = DecisionTreeRegressor(max_depth=depth, min_samples_leaf=20, random_state=0).fit(base[tr], y[tr])
    report(f"Decision tree, depth {depth or 'unlimited'}", t.predict(base[te]), tree_nodes(t))
# A tree with the same memory budget as the network (273 numbers ~ 55 nodes)
t = DecisionTreeRegressor(max_leaf_nodes=28, random_state=0).fit(base[tr], y[tr])
report("Decision tree, same size as the network", t.predict(base[te]), tree_nodes(t))
rf = RandomForestRegressor(n_estimators=100, max_depth=12, min_samples_leaf=20, n_jobs=-1,
                           random_state=0).fit(base[tr], y[tr])
report("Random forest, 100 trees", rf.predict(base[te]), sum(tree_nodes(e) for e in rf.estimators_))
gb = HistGradientBoostingRegressor(random_state=0).fit(base[tr], y[tr])
gb_nodes = sum(p.nodes.size for it in gb._predictors for p in it) * 5
report("Gradient-boosted trees (100 trees)", gb.predict(base[te]), gb_nodes)

print("\n=== 2. Time series: add the past few hours ===")
pearson_hist = np.column_stack([base, df["dtemp1"], df["dtemp3"], df["wind3"]])
report("Network, 7 inputs (now)", *nn(base))
report("Network + Pearson's last 3 hours", *nn(pearson_hist))
report("Network + block's own gap 1 h ago", *nn(np.column_stack([base, df["gap_prev"]])))
