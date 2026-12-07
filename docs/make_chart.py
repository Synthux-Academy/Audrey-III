#!/usr/bin/env python3
"""Build docs/MIDI-implementation-chart.pdf from docs/MIDI-implementation-chart.md.

    python3 docs/make_chart.py

Edit the Markdown file, then run this. It renders the chart as an A4 HTML page
(chart and legend on page 1, notes on page 2) and prints it to PDF with headless
Google Chrome. Set CHROME to the Chrome binary if it isn't in the usual place.
Optional arguments: source .md and output .pdf.
"""
import html, os, re, shutil, subprocess, sys, tempfile

here = os.path.dirname(os.path.abspath(__file__))
src = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "MIDI-implementation-chart.md")
pdf = sys.argv[2] if len(sys.argv) > 2 else os.path.splitext(src)[0] + ".pdf"
lines = open(src, encoding="utf-8").read().splitlines()

def inline(t):
    t = html.escape(t)
    t = re.sub(r"\*\*(.+?)\*\*", r"<b>\1</b>", t)
    t = re.sub(r"(\*{6,})", r'<span class="na">\1</span>', t)
    return t

def cells(line):
    return [c.strip() for c in line.strip().strip("|").split("|")]

title = lines[0].lstrip("# ").strip()
meta = lines[2].strip()

# Chart table: first table in the file
i = next(k for k, l in enumerate(lines) if l.startswith("| Function"))
rows = []
i += 2
while i < len(lines) and lines[i].startswith("|"):
    rows.append(cells(lines[i]))
    i += 1

# Group rows by the function name in column 1 for rowspans
groups = []
for r in rows:
    if r[0]:
        groups.append([r])
    else:
        groups[-1].append(r)

body = []
for g in groups:
    name = re.sub(r"\*\*", "", g[0][0])
    for k, r in enumerate(g):
        tr = []
        if k == 0:
            tr.append(f'<th class="fn" rowspan="{len(g)}">{html.escape(name)}</th>')
        tr.append(f'<td class="sub">{inline(r[1])}</td>')
        tr.append(f'<td class="c">{inline(r[2])}</td>')
        tr.append(f'<td class="c">{inline(r[3])}</td>')
        tr.append(f'<td class="rm">{inline(r[4])}</td>')
        cls = ' class="gstart"' if k == 0 else ""
        body.append(f"<tr{cls}>" + "".join(tr) + "</tr>")

# Notes: numbered items with optional "-" sub-bullets, until the legend table
j = next(k for k, l in enumerate(lines) if l.startswith("## Notes")) + 1
notes, cur = [], None
legend_rows = []
while j < len(lines):
    l = lines[j]
    if l.startswith("|"):
        c = cells(l)
        if any(c) and not set("".join(c)) <= set("-:"):
            legend_rows.append(c)
    elif re.match(r"^\d+\. ", l):
        cur = {"text": re.sub(r"^\d+\. ", "", l), "subs": []}
        notes.append(cur)
    elif re.match(r"^\s+- ", l):
        cur["subs"].append(re.sub(r"^\s+- ", "", l))
    elif l.strip() and cur is not None:
        if cur["subs"]:
            cur["subs"][-1] += " " + l.strip()
        else:
            cur["text"] += " " + l.strip()
    j += 1

notes_html = []
for n in notes:
    s = f"<li>{inline(n['text'])}"
    if n["subs"]:
        s += "<ul>" + "".join(f"<li>{inline(x)}</li>" for x in n["subs"]) + "</ul>"
    notes_html.append(s + "</li>")

legend_html = "".join(
    "<tr>" + "".join(f"<td>{inline(c)}</td>" for c in r) + "</tr>" for r in legend_rows
)

page = f"""<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>{html.escape(title)}</title>
<style>
@page {{ size: A4; margin: 14mm 14mm 14mm 14mm; }}
* {{ box-sizing: border-box; }}
body {{ font-family: "Helvetica Neue", Helvetica, Arial, sans-serif; font-size: 8.3pt; color: #000; margin: 0; }}
header {{ display: flex; justify-content: space-between; align-items: baseline; border-bottom: 1.5pt solid #000; padding-bottom: 3pt; margin-bottom: 6pt; }}
h1 {{ font-size: 13pt; margin: 0; letter-spacing: .2pt; }}
.meta {{ font-size: 8.6pt; }}
table.chart {{ width: 100%; border-collapse: collapse; }}
table.chart th, table.chart td {{ border: .6pt solid #000; padding: 1.1pt 4pt; vertical-align: middle; line-height: 1.2; }}
table.chart thead th {{ background: #e6e6e6; font-weight: bold; text-align: center; }}
th.fn {{ text-align: left; font-weight: bold; width: 17%; background: #f4f4f4; }}
td.sub {{ width: 13%; }}
td.c {{ text-align: center; width: 13%; }}
td.rm {{ width: 44%; }}
tr.gstart > * {{ border-top-width: 1.2pt; }}
.na {{ letter-spacing: -.5pt; color: #444; }}
h2 {{ font-size: 10pt; margin: 9pt 0 3pt; }}
ol {{ margin: 0; padding-left: 14pt; }}
ol > li {{ margin-bottom: 2.4pt; line-height: 1.3; }}
ul {{ margin: 1pt 0 0; padding-left: 12pt; }}
ul > li {{ margin-bottom: 1pt; }}
table.legend {{ width: 100%; border-collapse: collapse; margin-top: 8pt; border: 1.2pt solid #000; }}
table.legend td {{ padding: 2pt 5pt; }}
.notes {{ break-before: page; }}
</style></head>
<body>
<header><h1>{html.escape(title)}</h1><div class="meta">{inline(meta)}</div></header>
<table class="chart">
<thead><tr><th colspan="2">Function</th><th>Transmitted</th><th>Recognized</th><th>Remarks</th></tr></thead>
<tbody>
{chr(10).join(body)}
</tbody></table>
<table class="legend">{legend_html}</table>
<div class="notes"><h2>Notes</h2><ol>{"".join(notes_html)}</ol></div>
</body></html>
"""
def find_chrome():
    candidates = [
        os.environ.get("CHROME"),
        "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
        shutil.which("google-chrome"),
        shutil.which("chromium"),
        shutil.which("chrome"),
    ]
    for c in candidates:
        if c and os.path.exists(c):
            return c
    sys.exit("Chrome not found: set CHROME to its binary")

with tempfile.TemporaryDirectory() as tmp:
    page_path = os.path.join(tmp, "chart.html")
    open(page_path, "w", encoding="utf-8").write(page)
    subprocess.run(
        [find_chrome(), "--headless=new", "--disable-gpu", "--no-pdf-header-footer",
         f"--print-to-pdf={os.path.abspath(pdf)}", "file://" + page_path],
        check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
print(f"{len(rows)} chart rows, {len(notes)} notes -> {pdf}")
