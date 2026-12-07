# GenAI declaration: written with Claude (Anthropic) for the SEH500 project.
"""Make the report's figures from the ECCC data and the exported model.

Usage: python report_figures.py <folder with h_<station>_<year>_<month>.csv files>

Writes to docs/:
  fig_gap_heatmap.png    normal gap (downtown - Pearson) by hour and month, 2014-2022
  fig_week.png           one test week: the board's expected gap vs the real gap
  fig_false_alarms.png   false hot-spot alarms by method, test years 2024-2025

The network's predictions are computed exactly as the board computes them (integer
Q4.11 pipeline, weights from model/weights.bin, scaling from model/scaling.json),
and checked against model/test_vectors.csv before any figure is drawn.
"""
import glob
import json
import os
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd
from matplotlib.colors import LinearSegmentedColormap, TwoSlopeNorm
from sklearn.linear_model import LinearRegression

DATA = sys.argv[1]
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCS = os.path.join(ROOT, "docs")
COLS = {"Date/Time (LST)": "time", "Temp (°C)": "temp", "Rel Hum (%)": "rh", "Wind Spd (km/h)": "wind"}

# Palette (light mode)
INK, INK2, GRID, AXIS = "#191919", "#666666", "#e7e7e7", "#c2c2c2"
BLUE, GRAY_BAR = "#257de0", "#c2c2c2"
plt.rcParams.update({"font.size": 10, "text.color": INK, "axes.labelcolor": INK2, "xtick.color": INK2,
                     "ytick.color": INK2, "axes.edgecolor": AXIS, "axes.spines.top": False,
                     "axes.spines.right": False, "figure.dpi": 100, "savefig.dpi": 200})


def load(station_id):
    files = sorted(glob.glob(os.path.join(DATA, f"h_{station_id}_*.csv")))
    df = pd.concat(pd.read_csv(f, encoding="utf-8-sig", usecols=list(COLS)) for f in files)
    df = df.rename(columns=COLS)
    df["time"] = pd.to_datetime(df["time"])
    return df.set_index("time").sort_index()


df = load(51459).join(load(31688), lsuffix="_p", rsuffix="_d", how="inner")
df = df.dropna(subset=["temp_p", "temp_d", "rh_p", "wind_p"])
temp10 = np.round(df["temp_p"].values * 10).astype(np.int64)
rh10 = np.round(df["rh_p"].values * 10).astype(np.int64)
wind10 = np.round(df["wind_p"].values * 10).astype(np.int64)
hour, doy, mon, yr = df.index.hour.values, df.index.dayofyear.values, df.index.month.values, df.index.year.values
gap = np.round((df["temp_d"].values - df["temp_p"].values) * 10) / 10
tr, te = yr <= 2022, yr >= 2024

# ---------- The board's integer pipeline ----------
sc = json.load(open(os.path.join(ROOT, "model", "scaling.json"), encoding="utf-8"))
w = np.fromfile(os.path.join(ROOT, "model", "weights.bin"), dtype="<i2").astype(np.int64)
assert list(w[:5]) == [3, 7, 16, 8, 1]
shapes, pos, layers = [(16, 7), (8, 16), (1, 8)], 5, []
for o, i in shapes:
    W = w[pos:pos + o * i].reshape(o, i); pos += o * i
    b = w[pos:pos + o]; pos += o
    layers.append((W, b))
M10 = np.array([sc["M10"][k] for k in ("temp", "rh", "wind")])
K = np.array([sc["K"][k] for k in ("temp", "rh", "wind")])
S, KO, MO10, ONE, ZMAX = sc["S"], sc["KO"], sc["MO10"], 2048, 4 * 2048
mu, sd = np.array(sc["float_stats"]["mu"]), np.array(sc["float_stats"]["sd"])
h24, d366 = np.arange(24), np.arange(1, 367)
hour_tab = np.clip(np.round((np.column_stack([np.sin(2 * np.pi * h24 / 24), np.cos(2 * np.pi * h24 / 24)])
                             - mu[3:5]) / sd[3:5] * ONE), -ZMAX, ZMAX).astype(np.int64)
doy_tab = np.clip(np.round((np.column_stack([np.sin(2 * np.pi * d366 / 365), np.cos(2 * np.pi * d366 / 365)])
                            - mu[5:7]) / sd[5:7] * ONE), -ZMAX, ZMAX).astype(np.int64)


def board(t10, r10, w10, h, d):
    x = np.clip(((np.column_stack([t10, r10, w10]) - M10) * K) >> S, -ZMAX, ZMAX)
    a = np.column_stack([x, hour_tab[h], doy_tab[d - 1]])
    for n, (W, b) in enumerate(layers):
        a = np.clip((a @ W.T + (b << 11)) >> 11, -32768, 32767)
        if n < len(layers) - 1:
            a = np.maximum(a, 0)
    return ((a[:, 0] * KO) >> S) + MO10


tv = pd.read_csv(os.path.join(ROOT, "model", "test_vectors.csv"))
got = board(tv.temp10.values, tv.rh10.values, tv.wind10.values, tv.hour.values, tv.doy.values)
assert (got == tv.gap10.values).all(), "pipeline does not match the test vectors"
print(f"board pipeline matches all {len(tv)} test vectors")
nn = board(temp10, rh10, wind10, hour, doy) / 10


def false_alarm(pred):
    return ((pred - gap[te]) < -1.5).mean() * 100   # normal hour flagged: real gap > expected + 1.5


def mae(pred):
    return np.abs(pred - gap[te]).mean()


# ---------- Figure A: heatmap of the normal gap ----------
tab = pd.Series(gap[tr]).groupby([mon[tr], hour[tr]]).mean().unstack()
cmap = LinearSegmentedColormap.from_list("div", ["#1b64be", "#84b9f3", "#efefef", "#f4a3a3", "#c22e2f"])
lim = np.ceil(np.abs(tab.values).max() * 2) / 2
fig, ax = plt.subplots(figsize=(7.2, 3.4))
im = ax.imshow(tab.values, aspect="auto", cmap=cmap, norm=TwoSlopeNorm(0, -lim, lim))
ax.set_xticks(range(0, 24, 3), [f"{h:02d}:00" for h in range(0, 24, 3)])
ax.set_yticks(range(12), ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"])
ax.set_xlabel("Hour of day (local standard time)")
ax.tick_params(length=0)
for s in ax.spines.values():
    s.set_visible(False)
cb = fig.colorbar(im, ax=ax, fraction=0.04, pad=0.02)
cb.set_label("Downtown − Pearson (°C)", color=INK2)
cb.outline.set_visible(False)
ax.set_title("Normal downtown − Pearson gap by month and hour, 2014–2022",
             loc="left", fontsize=10.5, fontweight="bold", color=INK)
fig.tight_layout()
fig.savefig(os.path.join(DOCS, "fig_gap_heatmap.png"))
print(f"heatmap range {tab.values.min():+.2f} .. {tab.values.max():+.2f} C")

# ---------- Figure B: one test week ----------
t0, t1 = pd.Timestamp("2024-07-08"), pd.Timestamp("2024-07-15")
wk = (df.index >= t0) & (df.index < t1)
fig, ax = plt.subplots(figsize=(7.2, 3.0))
ax.grid(axis="y", color=GRID, linewidth=0.8)
ax.axhline(0, color=AXIS, linewidth=0.8)
ax.plot(df.index[wk], gap[wk], color=INK2, linewidth=1.3, label="Real gap (downtown − Pearson)")
ax.plot(df.index[wk], nn[wk], color=BLUE, linewidth=2, label="Expected gap (board's network)")
ax.plot(df.index[wk], nn[wk] + 1.5, color=BLUE, linewidth=1, linestyle="--", label="Hot-spot line (expected + 1.5 °C)")
ax.set_ylabel("°C")
ax.xaxis.set_major_locator(matplotlib.dates.DayLocator())
ax.xaxis.set_major_formatter(matplotlib.dates.DateFormatter("%a %d"))
ax.set_xlim(t0, t1)
ax.tick_params(length=0)
fig.legend(loc="lower center", frameon=False, fontsize=8, ncol=3)
wk_err = np.abs(nn[wk] - gap[wk]).mean()
ax.set_title(f"Test week, July 8–14, 2024 (average error {wk_err:.2f} °C)",
             loc="left", fontsize=10.5, fontweight="bold", color=INK)
fig.tight_layout(rect=(0, 0.08, 1, 1))
fig.savefig(os.path.join(DOCS, "fig_week.png"))
print(f"week MAE {wk_err:.3f} C, hours above hot-spot line {(gap[wk] > nn[wk] + 1.5).sum()} of {wk.sum()}")

# ---------- Figure C: false alarms by method ----------
hourly = pd.Series(gap[tr]).groupby(hour[tr]).mean().reindex(hour[te]).values
hm = pd.Series(gap[tr]).groupby([hour[tr], mon[tr]]).mean()
hm_pred = np.array([hm.get((h, m), np.nan) for h, m in zip(hour[te], mon[te])])
X = np.column_stack([df["temp_p"], df["rh_p"], df["wind_p"], np.sin(2 * np.pi * hour / 24),
                     np.cos(2 * np.pi * hour / 24), np.sin(2 * np.pi * doy / 365), np.cos(2 * np.pi * doy / 365)])
lin = LinearRegression().fit(X[tr], gap[tr]).predict(X[te])
methods = [("Raw subtraction (gap = 0)", np.zeros(te.sum())), ("Average gap by hour", hourly),
           ("Linear regression", lin), ("Average gap by hour and month", hm_pred),
           ("Our network (int16, on the board)", nn[te])]
rows = [(name, false_alarm(p), mae(p)) for name, p in methods]
for r in rows:
    print(f"{r[0]:36s} false alarms {r[1]:5.1f} %   MAE {r[2]:.3f} C")
rows.sort(key=lambda r: r[1])
fig, ax = plt.subplots(figsize=(7.2, 2.7))
ys = np.arange(len(rows))[::-1]
for y, (name, fa, err) in zip(ys, rows):
    ours = name.startswith("Our")
    ax.barh(y, fa, height=0.6, color=BLUE if ours else GRAY_BAR)
    ax.text(fa + 0.3, y, f"{fa:.1f} %   (average error {err:.2f} °C)", va="center", fontsize=9,
            color=INK, fontweight="bold" if ours else "normal")
ax.set_yticks(ys, [r[0] for r in rows])
ax.set_xlabel("Normal hours wrongly flagged as hot spots, 2024–2025 (%)")
ax.set_xlim(0, max(r[1] for r in rows) * 1.85)
ax.tick_params(length=0)
ax.spines["left"].set_visible(False)
ax.set_title("False hot-spot alarms by method, test years 2024–2025",
             loc="left", fontsize=10.5, fontweight="bold", color=INK)
fig.tight_layout()
fig.savefig(os.path.join(DOCS, "fig_false_alarms.png"))
print("wrote docs/fig_gap_heatmap.png, docs/fig_week.png, docs/fig_false_alarms.png")
