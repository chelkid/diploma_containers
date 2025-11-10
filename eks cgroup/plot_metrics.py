#!/usr/bin/env python3
# Usage: python3 plot_metrics.py <metric1.csv> <metric2.csv>

import sys
import pandas as pd
import matplotlib.pyplot as plt

if len(sys.argv) != 3:
    print("Usage: python3 plot_metrics.py <metric1.csv> <metric2.csv>")
    sys.exit(1)

files = sys.argv[1:]
labels = ["Domyślny (bez ograniczeń)", "Ograniczony (cgroup)"]
colors = ['tab:blue', 'tab:orange']

data = []
for fn, label in zip(files, labels):
    df = pd.read_csv(fn)
    start_time = df['timestamp'].iloc[0]
    df['czas'] = df['timestamp'] - start_time   
    df = df[df['czas'] <= 60]
    df['etykieta'] = label
    data.append(df)

# Pids figure
plt.figure(figsize=(8,5))
for i, df in enumerate(data):
    plt.plot(df['czas'], df['pids_current'], label=df['etykieta'].iloc[0],
             color=colors[i % len(colors)], linewidth=2, marker='o', markersize=3)
plt.title('Liczba procesów (PIDs)')
plt.xlabel('Czas (sekundy)')
plt.ylabel('Bieżąca liczba procesów')
plt.xlim(0, 60)
plt.grid(True)
plt.legend()
plt.tight_layout()
plt.savefig('pids_porownanie_60s.png', dpi=150)
print("[+] Zapisano: pids_porownanie_60s.png")

# Memory figure 
plt.figure(figsize=(8,5))
for i, df in enumerate(data):
    plt.plot(df['czas'], df['memory_current_bytes']/1024/1024, label=df['etykieta'].iloc[0],
             color=colors[i % len(colors)], linewidth=2, marker='o', markersize=3)
plt.title('Użycie pamięci (MiB)')
plt.xlabel('Czas (sekundy)')
plt.ylabel('Zużyta pamięć (MiB)')
plt.xlim(0, 60)
plt.grid(True)
plt.legend()
plt.tight_layout()
plt.savefig('pamiec_porownanie_60s.png', dpi=150)
print("[+] Zapisano: pamiec_porownanie_60s.png")

plt.show()
