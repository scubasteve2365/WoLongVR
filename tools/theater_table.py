"""Table of Theater runs from theater_all.py (lab only, MIT).
  py -3.12 theater_table.py <evidence day folder> <ref tag> <tag> [<tag> ...]
In-engine entries: scene time = first to last frame change of the game's scene counter (loading excluded); the scene is
right when it matches the reference (flat). Video entries (flat speed under 0.9) play by the clock: whole length compared.
Fast s = seconds above 33 scene frames a second. Log column: from the mod log of that launch (mod_<first entry>.log)."""
import glob, json, os, re, sys

day, tags = sys.argv[1], sys.argv[2:]
runs, logs = {}, {}
for t in tags:
    d = {}
    for l in open(os.path.join(day, "theater_" + t, "times.jsonl")):
        r = json.loads(l)
        if "active_s" in r: d[r["entry"]] = r
    runs[t] = d
    logs[t] = sorted((int(os.path.basename(x)[4:-4]), x) for x in glob.glob(os.path.join(day, "theater_" + t, "mod_*.log")))


def logflags(t, r):
    c = [x for k, x in logs[t] if k <= r["entry"]]
    if not c or r["log1"] <= r["log0"]: return ""
    with open(c[-1], "rb") as f:
        f.seek(r["log0"]); s = f.read(r["log1"] - r["log0"]).decode("utf-8", "replace")
    out = []
    for pat, name in ((r"RATE game frame rate 30 -> 72", "30 overwritten"), (r"kept at the scene rate off", "hold off"),
                      (r"hold under a void ran out", "300 s cap"), (r"renewed", "renewed")):
        k = len(re.findall(pat, s))
        if k: out.append("%s x%d" % (name, k))
    return ", ".join(out)


ref = tags[0]
print("| # | kind | " + " | ".join("%s s" % t for t in tags) + " | " + " | ".join("%s vs flat" % t for t in tags[1:]) +
      " | " + " | ".join("%s fast s" % t for t in tags[1:]) + " | " + " | ".join("%s log" % t for t in tags[1:]) + " |")
print("|" + "---|" * (2 + len(tags) + 3 * (len(tags) - 1)))
for n in sorted(runs[ref]):
    r0 = runs[ref][n]
    video = (r0.get("speed") or 1) < 0.9
    key = "active_s" if video else "wall_s"
    row = [str(n), "video" if video else "in-engine"]
    row += ["%.1f" % runs[t][n][key] if n in runs[t] else "-" for t in tags]
    row += ["%+.1f %%" % (100 * (runs[t][n][key] / r0[key] - 1)) if n in runs[t] else "-" for t in tags[1:]]
    row += [("%.1f" % runs[t][n]["s_over_33"] if not video else "n/a") if n in runs[t] else "-" for t in tags[1:]]
    row += [logflags(t, runs[t][n]) if n in runs[t] else "" for t in tags[1:]]
    print("| " + " | ".join(row) + " |")
