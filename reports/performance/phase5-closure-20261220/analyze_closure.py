import csv, os, statistics
from collections import defaultdict

base = os.path.dirname(os.path.abspath(__file__))
rows = list(csv.DictReader(open(os.path.join(base, "summary.csv"), encoding="utf-8")))
print(f"Total CSV rows: {len(rows)}")
bad = [r for r in rows if r["sequence_verified"] != "true" or r["exit_code"] != "0"]
print(f"Failed/unverified rows: {len(bad)}")

groups = defaultdict(list)
for r in rows:
    groups[(int(r["payload_bytes"]), r["queue_type"], int(r["batch_size"]))].append(r)

order = {"spsc": 0, "matched_spsc": 1, "preconstructed_spsc": 2, "mutex": 3, "direct_mutex": 4}
stats = {}
print("\n=== PHASE 5 CLOSURE FAIR COMPARISON (WSL2 per-thread 0,2 | 5M x 5 x 3 inv = 15 reps/config) ===")
print(f"{'B':>3s} {'Queue':20s} {'Bs':>2s} | {'TP Med':>7s} {'TP Mean':>7s} {'SD(n-1)':>7s} {'Min':>7s} {'Max':>7s} | {'Sync/i':>6s} {'PRef':>7s} {'CRef':>7s} {'POcc':>5s} {'COcc':>5s}")
print("-" * 124)
for k in sorted(groups.keys(), key=lambda x: (x[0], order[x[1]], x[2])):
    rs = groups[k]
    tps = [float(r["throughput_items_per_second"]) / 1e6 for r in rs]
    spis = [float(r["sync_ops_per_item"]) for r in rs]
    pref = [int(r["prod_refreshes"]) for r in rs]
    cref = [int(r["cons_refreshes"]) for r in rs]
    pocc = [float(r["prod_batch_occ"]) for r in rs]
    cocc = [float(r["cons_batch_occ"]) for r in rs]
    s = {
        "med": statistics.median(tps),
        "mean": statistics.mean(tps),
        "sd": statistics.stdev(tps) if len(tps) > 1 else 0.0,
        "min": min(tps),
        "max": max(tps),
        "spi": statistics.mean(spis),
        "pref": statistics.mean(pref),
        "cref": statistics.mean(cref),
        "pocc": statistics.mean(pocc),
        "cocc": statistics.mean(cocc),
    }
    stats[k] = s
    pb, q, bs = k
    print(f"{pb:3d} {q:20s} {bs:2d} | {s['med']:7.2f} {s['mean']:7.2f} {s['sd']:7.2f} {s['min']:7.2f} {s['max']:7.2f} | {s['spi']:6.4f} {s['pref']:7.0f} {s['cref']:7.0f} {s['pocc']:5.2f} {s['cocc']:5.2f}")

print("\n=== CENTRAL QUESTION: MATCHED BATCHING vs PRODUCTION SPSC ===")
for pb in [8, 64, 256]:
    s1 = stats[(pb, "spsc", 1)]["med"]
    mb1 = stats[(pb, "matched_spsc", 1)]["med"]
    print(f"  {pb:3d}B control: prod_spsc={s1:6.2f} vs matched B=1={mb1:6.2f} ({mb1/s1:.2f}x, {((mb1-s1)/s1)*100:+6.1f}%)")
    for bs in [4, 16, 64]:
        mb = stats[(pb, "matched_spsc", bs)]["med"]
        print(f"  {pb:3d}B matched B={bs:2d}: {mb:6.2f} vs B=1={mb1:6.2f} ({mb/mb1:.2f}x, {((mb-mb1)/mb1)*100:+6.1f}%) | vs prod_spsc ({mb/s1:.2f}x) | rel/i={stats[(pb,'matched_spsc',bs)]['spi']:.4f}")

# Generate SVG charts
charts = os.path.join(base, "charts")
os.makedirs(charts, exist_ok=True)

def chart_fair(payload):
    cats = ["prod SPSC", "match B=1", "match B=4", "match B=16", "match B=64", "pre B=64", "dmtx B=64"]
    keys = [
        (payload, "spsc", 1),
        (payload, "matched_spsc", 1),
        (payload, "matched_spsc", 4),
        (payload, "matched_spsc", 16),
        (payload, "matched_spsc", 64),
        (payload, "preconstructed_spsc", 64),
        (payload, "direct_mutex", 64),
    ]
    colors = ["#1d4ed8", "#60a5fa", "#3b82f6", "#2563eb", "#1e3a8a", "#7c3aed", "#059669"]
    vals = [stats[k]["med"] for k in keys]
    max_y = max(vals) * 1.18
    w, h = 780, 420
    pl, pr, pt, pb = 78, 30, 58, 72
    pw, ph = w - pl - pr, h - pt - pb
    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" font-family="Segoe UI, Arial, sans-serif">',
        '<rect width="100%" height="100%" fill="#fff"/>',
        f'<text x="{w/2}" y="25" text-anchor="middle" font-size="16" font-weight="bold" fill="#111">Fair Matched-Lifetime Comparison ({payload} B Payload, WSL2)</text>',
        f'<text x="{w/2}" y="43" text-anchor="middle" font-size="11" fill="#555">Identical payload gen &amp; validation, per-thread (0,2), median of 15 reps (5M x 5 x 3 inv)</text>',
    ]
    step = 100 if max_y > 300 else (50 if max_y > 120 else (20 if max_y > 50 else 10))
    tick = 0
    while tick <= max_y:
        y = pt + ph - (tick / max_y) * ph
        lines.append(f'<line x1="{pl}" y1="{y:.1f}" x2="{w-pr}" y2="{y:.1f}" stroke="#e5e7eb"/>')
        lines.append(f'<text x="{pl-8}" y="{y+4:.1f}" text-anchor="end" font-size="11" fill="#444">{tick}</text>')
        tick += step
    lines.append(f'<text x="18" y="{pt+ph/2}" transform="rotate(-90 18 {pt+ph/2})" text-anchor="middle" font-size="12" fill="#222">Throughput (M items/s)</text>')
    lines.append(f'<line x1="{pl}" y1="{pt}" x2="{pl}" y2="{pt+ph}" stroke="#333"/>')
    lines.append(f'<line x1="{pl}" y1="{pt+ph}" x2="{w-pr}" y2="{pt+ph}" stroke="#333"/>')
    gw = pw / len(cats)
    bw = gw * 0.62
    for i, c in enumerate(cats):
        bh = (vals[i] / max_y) * ph
        y = pt + ph - bh
        x = pl + i * gw + (gw - bw) / 2
        lines.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{bw:.1f}" height="{max(bh,2):.1f}" fill="{colors[i]}"/>')
        lines.append(f'<text x="{x+bw/2:.1f}" y="{y-5:.1f}" text-anchor="middle" font-size="10" fill="#111">{vals[i]:.1f}</text>')
        lines.append(f'<text x="{x+bw/2:.1f}" y="{pt+ph+20}" text-anchor="middle" font-size="10" fill="#333">{c}</text>')
    lines.append('</svg>')
    with open(os.path.join(charts, f"fair_comparison_{payload}b.svg"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines))

def chart_rel_per_item():
    bs = [1, 4, 16, 64]
    meas = [stats[(8, "matched_spsc", b)]["spi"] for b in bs]
    theo = [2.0 / b for b in bs]
    max_y = 2.4
    w, h = 720, 390
    pl, pr, pt, pb = 75, 30, 55, 65
    pw, ph = w - pl - pr, h - pt - pb
    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" font-family="Segoe UI, Arial, sans-serif">',
        '<rect width="100%" height="100%" fill="#fff"/>',
        f'<text x="{w/2}" y="25" text-anchor="middle" font-size="16" font-weight="bold" fill="#111">Release Stores per Item: Measured vs Theoretical 2/B (8 B)</text>',
        f'<text x="{w/2}" y="42" text-anchor="middle" font-size="11" fill="#555">MatchedLifetimeBatchedSPSCQueue, per-thread (0,2), WSL2 (mean of 15 reps)</text>',
    ]
    for tick in [0.0, 0.5, 1.0, 1.5, 2.0]:
        y = pt + ph - (tick / max_y) * ph
        lines.append(f'<line x1="{pl}" y1="{y:.1f}" x2="{w-pr}" y2="{y:.1f}" stroke="#e5e7eb"/>')
        lines.append(f'<text x="{pl-8}" y="{y+4:.1f}" text-anchor="end" font-size="11" fill="#444">{tick:.1f}</text>')
    lines.append(f'<text x="18" y="{pt+ph/2}" transform="rotate(-90 18 {pt+ph/2})" text-anchor="middle" font-size="12" fill="#222">Release Stores / Item</text>')
    lines.append(f'<line x1="{pl}" y1="{pt}" x2="{pl}" y2="{pt+ph}" stroke="#333"/>')
    lines.append(f'<line x1="{pl}" y1="{pt+ph}" x2="{w-pr}" y2="{pt+ph}" stroke="#333"/>')
    gw = pw / len(bs)
    bw = gw * 0.28
    for i, b in enumerate(bs):
        gx = pl + i * gw + gw * 0.20
        for j, (val, col) in enumerate([(theo[i], "#9ca3af"), (meas[i], "#1d4ed8")]):
            bh = (val / max_y) * ph
            y = pt + ph - bh
            x = gx + j * (bw + 6)
            lines.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{bw:.1f}" height="{max(bh,2):.1f}" fill="{col}"/>')
            lines.append(f'<text x="{x+bw/2:.1f}" y="{y-4:.1f}" text-anchor="middle" font-size="10" fill="#222">{val:.3f}</text>')
        lines.append(f'<text x="{pl+i*gw+gw/2:.1f}" y="{pt+ph+22}" text-anchor="middle" font-size="12" font-weight="bold" fill="#222">Batch {b}</text>')
    lines.append(f'<rect x="{pl+180}" y="{h-22}" width="12" height="12" fill="#9ca3af"/>')
    lines.append(f'<text x="{pl+197}" y="{h-12}" font-size="11" fill="#222">Theoretical lower bound (2/B)</text>')
    lines.append(f'<rect x="{pl+390}" y="{h-22}" width="12" height="12" fill="#1d4ed8"/>')
    lines.append(f'<text x="{pl+407}" y="{h-12}" font-size="11" fill="#222">Measured (matched_spsc)</text>')
    lines.append('</svg>')
    with open(os.path.join(charts, "matched_releases_per_item.svg"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines))

for p in [8, 64, 256]:
    chart_fair(p)
chart_rel_per_item()
print("\nGenerated 4 SVG charts in", charts)
