"""Generate standalone, deterministic HTML from actual benchmark output."""
import html
import json
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
data = json.loads(subprocess.check_output([root/"build/contextvault", "benchmark"]))
(root/"artifacts/benchmark.json").write_text(json.dumps(data, indent=2)+"\n")
p, b = data["proposed"], data["baseline"]
rows = "\n".join(
    f"<tr><th>{html.escape(d['query'])}</th><td>{html.escape(', '.join(d['proposed_ids']))}</td>"
    f"<td>{html.escape(', '.join(d['baseline_ids']))}</td></tr>" for d in data["details"])
bars = "".join(f'<div class="barrow"><span>{label}</span><div class="track"><i style="width:{v*100:.1f}%"></i></div><strong>{v:.1%}</strong></div>'
               for label,v in [("ContextVault", p["gold_recall"]),("Relevance only",b["gold_recall"])])
page = f"""<!doctype html>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>ContextVault Retrieval Report</title>
<style>
*{{box-sizing:border-box}}body{{margin:0;background:#07131b;color:#c7d5dd;font-family:system-ui,sans-serif}}
main{{max-width:1080px;margin:auto;padding:48px 24px}}header{{border-bottom:1px solid #274251;margin-bottom:28px;padding-bottom:24px}}
h1{{font-size:42px;color:#edf8ff;letter-spacing:-2px;margin:8px 0}}h2{{font-size:20px;color:#edf8ff}}
.eyebrow{{font-size:12px;font-weight:bold;letter-spacing:3px;color:#70d8bd}}.grid{{display:grid;grid-template-columns:repeat(auto-fit,minmax(200px,1fr));gap:16px}}
.card,section{{background:#10232e;border:1px solid #284755;border-radius:12px;padding:20px;margin:0 0 18px}}
.card strong{{display:block;color:#72e3c2;font-size:34px;letter-spacing:-1px}}.card span{{font-size:14px}}
section{{margin-top:12px}}.barrow{{display:grid;grid-template-columns:130px 1fr 70px;align-items:center;gap:12px;margin:12px 0}}
.track{{background:#263944;height:16px;border-radius:24px;overflow:hidden}}.track i{{display:block;height:100%;background:#70d8bd;border-radius:24px}}.barrow+div .track i{{background:#90a9b9}}
table{{border-collapse:collapse;width:100%;font-size:14px;table-layout:fixed}}td,th{{border-bottom:1px solid #284755;text-align:left;padding:12px;overflow-wrap:anywhere}}
th:first-child{{width:20%}}thead{{color:#8fd9c8}}p{{line-height:1.6}}code{{color:#b0f9d5}}footer{{font-size:12px;color:#91abb8}}
</style><main><header><div class="eyebrow">CONTEXTVAULT / EVALUATION</div>
<h1>Evidence, not repetition.</h1><p>Five synthetic queries. A deliberately duplicate-heavy corpus. Identical budget of {data['budget_per_query']} estimated word units per query.</p></header>
<div class="grid">
<div class="card"><strong>{p['gold_recall']:.1%}</strong><span>Unique gold-document recall</span></div>
<div class="card"><strong>{p['exact_duplicate_chunks']}</strong><span>Exact duplicate chunks selected</span></div>
<div class="card"><strong>{p['budget_units_used']}</strong><span>Aggregate estimated units used</span></div>
</div><section><h2>Recall under equal budget</h2>{bars}<p>Relevance-only retrieval used {b['budget_units_used']} units and selected {b['exact_duplicate_chunks']} exact duplicates. Mirrors count as the same fact as their guide.</p></section>
<section><h2>Per-query evidence groups</h2><table><thead><tr><th>Topic</th><th>ContextVault</th><th>Baseline</th></tr></thead><tbody>{rows}</tbody></table></section>
<section><h2>Interpretation</h2><p>The cooling scenario contains two relevant docs without the keyword “cooling.” Neither lexical method recovers them. The results show duplicate suppression on this engineered fixture, not general retrieval superiority or real-world answer accuracy.</p></section>
<footer>Generated locally by <code>python3 tools/report.py</code>. No external assets, trackers, or services.</footer></main>"""
(root/"artifacts/benchmark.html").write_text(page)
