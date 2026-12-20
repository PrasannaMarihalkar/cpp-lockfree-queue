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

order = {"spsc": 0, "batched_spsc": 1, "mutex": 2, "direct_mutex": 3}
stats = {}
print("\n=== PHASE 5 FULL SUMMARY (WSL2 per-thread 0,2 | 5M items x 5 reps x 3 inv = 15 reps/config) ===")
print(f"{'B':>3s} {'Queue':13s} {'Bs':>2s} {'Sync':10s} | {'TP Med':>7s} {'TP Mean':>7s} {'SD(n-1)':>7s} | {'Ops/i':>6s} {'Occ':>5s} {'Part':>4s} | {'SvcMed':>6s} {'Res50':>7s} {'Res99':>8s} {'Res999':>8s}")
print("-" * 124)
for k in sorted(groups.keys(), key=lambda x: (x[0], order[x[1]], x[2])):
    rs = groups[k]
    tps = [float(r["throughput_items_per_second"]) / 1e6 for r in rs]
    spis = [float(r["sync_ops_per_item"]) for r in rs]
    occs = [float(r["batch_occupancy"]) for r in rs]
    parts = [int(r["partial_batches"]) for r in rs]
    svc = [int(r["batch_service_median_ns"]) for r in rs if r["batch_service_median_ns"]]
    r50 = [int(r["item_residence_median_ns"]) for r in rs if r["item_residence_median_ns"]]
    r99 = [int(r["item_residence_p99_ns"]) for r in rs if r["item_residence_p99_ns"]]
    r999 = [int(r["item_residence_p999_ns"]) for r in rs if r["item_residence_p999_ns"]]
    s = {
        "sync": rs[0]["sync_kind"],
        "tp_med": statistics.median(tps),
        "tp_mean": statistics.mean(tps),
        "tp_sd": statistics.stdev(tps) if len(tps) > 1 else 0.0,
        "tp_min": min(tps),
        "tp_max": max(tps),
        "spi": statistics.mean(spis),
        "occ": statistics.mean(occs),
        "parts": statistics.mean(parts),
        "svc": statistics.median(svc) if svc else None,
        "r50": statistics.median(r50) if r50 else None,
        "r99": statistics.median(r99) if r99 else None,
        "r999": statistics.median(r999) if r999 else None,
    }
    stats[k] = s
    pb, q, bs = k
    svcs = f"{s['svc']:6.0f}" if s["svc"] is not None else "   N/A"
    r50s = f"{s['r50']:7.0f}" if s["r50"] is not None else "    N/A"
    r99s = f"{s['r99']:8.0f}" if s["r99"] is not None else "     N/A"
    r999s = f"{s['r999']:8.0f}" if s["r999"] is not None else "     N/A"
    print(f"{pb:3d} {q:13s} {bs:2d} {s['sync']:10s} | {s['tp_med']:7.2f} {s['tp_mean']:7.2f} {s['tp_sd']:7.2f} | {s['spi']:6.4f} {s['occ']:5.2f} {s['parts']:4.1f} | {svcs} {r50s} {r99s} {r999s}")

print("\n=== BATCHED SPSC vs SINGLE-ITEM SPSC ===")
for pb in [8, 64, 256]:
    s1 = stats[(pb, "spsc", 1)]["tp_med"]
    for bs in [1, 4, 16, 64]:
        sb = stats[(pb, "batched_spsc", bs)]["tp_med"]
        print(f"  {pb:3d}B B={bs:2d}: spsc={s1:6.2f} | batched_spsc={sb:6.2f} ({sb/s1:.2f}x, {((sb-s1)/s1)*100:+6.1f}%) | rel/i={stats[(pb,'batched_spsc',bs)]['spi']:.4f}")

# Generate SVG charts
charts = os.path.join(base, "charts")
os.makedirs(charts, exist_ok=True)

def chart_bspsc_vs_spsc(payload):
    bs = [1, 4, 16, 64]
    bspsc = [stats[(payload, "batched_spsc", b)]["tp_med"] for b in bs]
    dmtx = [stats[(payload, "direct_mutex", b)]["tp_med"] for b in bs]
    spsc = stats[(payload, "spsc", 1)]["tp_med"]
    max_y = max(bspsc + dmtx + [spsc]) * 1.18
    w, h = 760, 420
    pl, pr, pt, pb = 78, 30, 58, 72
    pw, ph = w - pl - pr, h - pt - pb
    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" font-family="Segoe UI, Arial, sans-serif">',
        '<rect width="100%" height="100%" fill="#fff"/>',
        f'<text x="{w/2}" y="25" text-anchor="middle" font-size="16" font-weight="bold" fill="#111">Batched SPSC vs Direct Batched Mutex ({payload} B, WSL2)</text>',
        f'<text x="{w/2}" y="43" text-anchor="middle" font-size="11" fill="#555">Per-thread pinned (0,2), median of 15 reps (5M items x 5 x 3 inv), usable cap 65,535</text>',
    ]
    step = 200 if max_y > 600 else (50 if max_y > 150 else (20 if max_y > 60 else 10))
    tick = 0
    while tick <= max_y:
        y = pt + ph - (tick / max_y) * ph
        lines.append(f'<line x1="{pl}" y1="{y:.1f}" x2="{w-pr}" y2="{y:.1f}" stroke="#e5e7eb"/>')
        lines.append(f'<text x="{pl-8}" y="{y+4:.1f}" text-anchor="end" font-size="11" fill="#444">{tick}</text>')
        tick += step
    lines.append(f'<text x="18" y="{pt+ph/2}" transform="rotate(-90 18 {pt+ph/2})" text-anchor="middle" font-size="12" fill="#222">Throughput (M items/s)</text>')
    lines.append(f'<line x1="{pl}" y1="{pt}" x2="{pl}" y2="{pt+ph}" stroke="#333"/>')
    lines.append(f'<line x1="{pl}" y1="{pt+ph}" x2="{w-pr}" y2="{pt+ph}" stroke="#333"/>')
    sy = pt + ph - (spsc / max_y) * ph
    lines.append(f'<line x1="{pl}" y1="{sy:.1f}" x2="{w-pr}" y2="{sy:.1f}" stroke="#1d4ed8" stroke-width="2" stroke-dasharray="6,4"/>')
    lines.append(f'<text x="{w-pr-6}" y="{sy-6:.1f}" text-anchor="end" font-size="10" fill="#1d4ed8">Single-item SPSCQueue: {spsc:.2f} M/s</text>')
    gw = pw / len(bs)
    bw = gw * 0.28
    for i, b in enumerate(bs):
        gx = pl + i * gw + gw * 0.20
        for j, (val, col) in enumerate([(bspsc[i], "#7c3aed"), (dmtx[i], "#059669")]):
            bh = (val / max_y) * ph
            y = pt + ph - bh
            x = gx + j * (bw + 6)
            lines.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{bw:.1f}" height="{max(bh,2):.1f}" fill="{col}"/>')
            lines.append(f'<text x="{x+bw/2:.1f}" y="{y-4:.1f}" text-anchor="middle" font-size="10" fill="#222">{val:.1f}</text>')
        lines.append(f'<text x="{pl+i*gw+gw/2:.1f}" y="{pt+ph+22}" text-anchor="middle" font-size="12" font-weight="bold" fill="#222">Batch {b}</text>')
    lines.append(f'<rect x="{pl+155}" y="{h-24}" width="12" height="12" fill="#7c3aed"/>')
    lines.append(f'<text x="{pl+172}" y="{h-14}" font-size="11" fill="#222">BatchedSPSCQueue</text>')
    lines.append(f'<rect x="{pl+335}" y="{h-24}" width="12" height="12" fill="#059669"/>')
    lines.append(f'<text x="{pl+352}" y="{h-14}" font-size="11" fill="#222">DirectBatchMutexRingQueue</text>')
    lines.append('</svg>')
    with open(os.path.join(charts, f"batched_spsc_vs_mutex_{payload}b.svg"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines))

def chart_formation():
    # Phase 5G measured results from raw/phase5g_batch_formation.log
    labels = ["Immediate (B=1)", "Batch 16 (no deadline)", "Batch 16 (2 us flush)"]
    p50 = [315, 4858, 1329]
    p99 = [15558, 343386, 349638]
    p999 = [48720, 423761, 429812]
    import math
    min_l, max_l = 2.0, 6.0  # 100 ns .. 1 ms
    w, h = 760, 420
    pl, pr, pt, pb = 82, 30, 58, 70
    pw, ph = w - pl - pr, h - pt - pb
    lines = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}" font-family="Segoe UI, Arial, sans-serif">',
        '<rect width="100%" height="100%" fill="#fff"/>',
        f'<text x="{w/2}" y="25" text-anchor="middle" font-size="16" font-weight="bold" fill="#111">Batch-Formation Latency (2 M/s Paced Arrival, 8 B, WSL2)</text>',
        f'<text x="{w/2}" y="43" text-anchor="middle" font-size="11" fill="#555">Application-level arrival model (log10 ns), BatchedSPSCQueue, 20k items</text>',
    ]
    for exp in [2, 3, 4, 5, 6]:
        val = 10 ** exp
        y = pt + ph - ((exp - min_l) / (max_l - min_l)) * ph
        lines.append(f'<line x1="{pl}" y1="{y:.1f}" x2="{w-pr}" y2="{y:.1f}" stroke="#e5e7eb"/>')
        lines.append(f'<text x="{pl-8}" y="{y+4:.1f}" text-anchor="end" font-size="11" fill="#444">{val:,} ns</text>')
    lines.append(f'<text x="18" y="{pt+ph/2}" transform="rotate(-90 18 {pt+ph/2})" text-anchor="middle" font-size="12" fill="#222">End-to-End Latency (ns, log10)</text>')
    lines.append(f'<line x1="{pl}" y1="{pt}" x2="{pl}" y2="{pt+ph}" stroke="#333"/>')
    lines.append(f'<line x1="{pl}" y1="{pt+ph}" x2="{w-pr}" y2="{pt+ph}" stroke="#333"/>')
    gw = pw / 3
    bw = gw * 0.22
    for i, lbl in enumerate(labels):
        gx = pl + i * gw + gw * 0.14
        for j, (vals, col) in enumerate([(p50, "#c4b5fd"), (p99, "#8b5cf6"), (p999, "#4c1d95")]):
            v = vals[i]
            bh = ((math.log10(v) - min_l) / (max_l - min_l)) * ph
            y = pt + ph - bh
            x = gx + j * (bw + 4)
            lines.append(f'<rect x="{x:.1f}" y="{y:.1f}" width="{bw:.1f}" height="{bh:.1f}" fill="{col}"/>')
            lines.append(f'<text x="{x+bw/2:.1f}" y="{y-4:.1f}" text-anchor="middle" font-size="9" fill="#222">{v}</text>')
        lines.append(f'<text x="{pl+i*gw+gw/2:.1f}" y="{pt+ph+22}" text-anchor="middle" font-size="11" font-weight="bold" fill="#222">{lbl}</text>')
    lx = pl + 200
    for txt, col in [("p50", "#c4b5fd"), ("p99", "#8b5cf6"), ("p99.9", "#4c1d95")]:
        lines.append(f'<rect x="{lx}" y="{h-24}" width="12" height="12" fill="{col}"/>')
        lines.append(f'<text x="{lx+17}" y="{h-14}" font-size="11" fill="#222">{txt}</text>')
        lx += 110
    lines.append('</svg>')
    with open(os.path.join(charts, "batch_formation_latency.svg"), "w", encoding="utf-8") as f:
        f.write("\n".join(lines))

for p in [8, 64, 256]:
    chart_bspsc_vs_spsc(p)
chart_formation()
print("\nGenerated 4 SVG charts in", charts)
