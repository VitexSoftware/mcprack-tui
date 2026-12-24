#!/usr/bin/env python3
"""Run the tasks of tasks.py against models of an mcprack LLM gateway.

Started by mcprack-tui in a terminal window; the job comes in the environment
(MCPRACK_BENCH_URL, _TOKEN, _MODELS, _TASKS, _REPEAT, _NOTE). Answers and automatic
verdicts become comparison records; each run also gets a report.md.

  bench.py                        run the job
  bench.py --report DIR [URL]     rebuild report.md from DIR/results.jsonl
"""
import json, os, secrets, sys, time, urllib.parse, urllib.request
from pathlib import Path

sys.dont_write_bytecode = True
from tasks import TASKS, _

DATA = Path(os.environ.get("XDG_DATA_HOME") or Path.home() / ".local/share") / "mcprack-tui"
TIMEOUT = 600

class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args):  # the token never follows a redirect
        return None

opener = urllib.request.build_opener(NoRedirect)

def chat(url, token, model, prompt):
    body = {"model": model, "messages": [{"role": "user", "content": prompt}], "stream": True,
            "stream_options": {"include_usage": True}}
    head = {"Authorization": "Bearer " + token, "Content-Type": "application/json", "User-Agent": "mcprack-bench"}
    start = time.monotonic()
    ms = lambda: int((time.monotonic() - start) * 1000)
    out = {"answer": "", "first_text_ms": -1, "prompt_tokens": -1, "completion_tokens": -1,
           "finish_reason": "", "error": ""}
    try:
        req = urllib.request.Request(url + "/llm/v1/chat/completions", json.dumps(body).encode(), head)
        with opener.open(req, timeout=TIMEOUT) as resp:
            for raw in resp:
                if ms() > TIMEOUT * 1000:
                    out["error"] = _("time limit %d s") % TIMEOUT
                    break
                if not raw.startswith(b"data:") or raw[5:].strip() == b"[DONE]":
                    continue
                d = json.loads(raw[5:])
                if d.get("error"):
                    out["error"] = str(d["error"])[:300]
                for c in d.get("choices") or []:
                    text = (c.get("delta") or {}).get("content")
                    if text:
                        if out["first_text_ms"] < 0:
                            out["first_text_ms"] = ms()
                        out["answer"] += text
                    out["finish_reason"] = c.get("finish_reason") or out["finish_reason"]
                if d.get("usage"):
                    for k in ("prompt_tokens", "completion_tokens"):
                        out[k] = d["usage"].get(k, -1)
    except Exception as e:  # recorded, never fatal
        out["error"] = "%s: %s" % (type(e).__name__, str(e)[:200])
    out["total_ms"] = ms()
    return out

def judge(row):
    if row["error"]:
        return "fail", row["error"]
    check = next((c for n, _p, c in TASKS if n == row["task"]), None)
    return check(row["answer"]) if check else ("", "")

def write_private(path, text):
    with open(os.open(path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600), "w") as f:
        f.write(text)

def records(url, rows, ids):
    """One comparison record per task, in the store mcprack-tui reads."""
    store = DATA / "comparisons" / urllib.parse.quote(url, safe="")
    store.mkdir(parents=True, exist_ok=True, mode=0o700)
    for name, prompt, _check in TASKS:
        runs = [{"label": "%s #%d [%s]" % (r["model"], r["rep"], name), "agent": "", "model": r["model"],
                 "settings": "", "status": "error" if r["error"] else "done", "serial": "", "screen": "",
                 "answer": r["answer"], "finish_reason": r["finish_reason"], "error": r["error"],
                 "skip_reason": "", "verdict": r["verdict"], "note": r["note"], "first_message": True,
                 **{k: r[k] for k in ("first_text_ms", "total_ms", "prompt_tokens", "completion_tokens")}}
                for r in rows if r["task"] == name]
        if not runs:
            continue
        ids.setdefault(name, "%d-%s" % (time.time(), secrets.token_hex(4)))
        path = store / (ids[name] + ".json")
        if path.exists():  # keep what the user has rated by hand
            old = {x["label"]: x for x in json.loads(path.read_text())["runs"]}
            for run in runs:
                if run["label"] in old:
                    run["verdict"], run["note"] = old[run["label"]]["verdict"], old[run["label"]]["note"]
        data = {"instance": url, "prompt": prompt, "created": int(ids[name].split("-")[0]), "runs": runs}
        write_private(path, json.dumps(data, ensure_ascii=False, indent=1))

def table(rows):
    """Passed/attempts for each model and task, median time, then what failed."""
    models = list(dict.fromkeys(r["model"] for r in rows))
    tasks = [n for n, _p, _c in TASKS if any(r["task"] == n for r in rows)]
    width = max([len(m) for m in models] + [5])
    lines = [_("Passed / attempts, median time of an answer"), "",
             " ".join([_("Model").ljust(width)] + ["%7s" % t[:7] for t in tasks] + ["%6s" % _("total"), "%6s" % _("time")])]
    for m in models:
        mine = [r for r in rows if r["model"] == m]
        cells = []
        for t in tasks:
            got = [r for r in mine if r["task"] == t]
            cells.append("%7s" % ("%d/%d" % (sum(r["verdict"] == "pass" for r in got), len(got)) if got else "-"))
        times = sorted(r["total_ms"] for r in mine if not r["error"])
        median = "%.0f s" % (times[len(times) // 2] / 1000) if times else "-"
        passed = "%d/%d" % (sum(r["verdict"] == "pass" for r in mine), len(mine))
        lines.append(" ".join([m.ljust(width)] + cells + ["%6s" % passed, "%6s" % median]))
    return "\n".join(lines)

def report(url, rows):
    failed = {}
    for r in rows:
        if r["verdict"] in ("partial", "fail"):
            key = (r["model"], r["task"], r["verdict"], r["note"])
            failed[key] = failed.get(key, 0) + 1
    words = {"partial": _("partly"), "fail": _("failed")}
    notes = ["%s, %s: %s %d× – %s" % (m, t, words[v], n, note) for (m, t, v, note), n in failed.items()]
    return "\n".join([url, "", table(rows), "", _("Not passed:")] + (notes or ["-"]) + [""])

def rebuild(directory, url):
    rows = [json.loads(l) for l in (directory / "results.jsonl").read_text().splitlines()]
    for r in rows:
        r["verdict"], r["note"] = judge(r)
    write_private(directory / "report.md", report(url, rows))

def run():
    url = os.environ["MCPRACK_BENCH_URL"].rstrip("/")
    token = os.environ.pop("MCPRACK_BENCH_TOKEN")
    models = os.environ["MCPRACK_BENCH_MODELS"].split("\n")
    wanted = os.environ["MCPRACK_BENCH_TASKS"].split("\n")
    repeat = int(os.environ.get("MCPRACK_BENCH_REPEAT", "3"))
    todo = [(n, p) for n, p, _c in TASKS if n in wanted]
    base = DATA / "benchmarks" / urllib.parse.quote(url, safe="")
    base.mkdir(parents=True, exist_ok=True, mode=0o700)
    directory = base / time.strftime("%Y-%m-%d_%H-%M-%S")
    directory.mkdir(mode=0o700)
    # What was asked and on what, so that a later run can be compared.
    write_private(directory / "run.json", json.dumps({
        "instance": url, "date": directory.name, "models": models, "repeat": repeat,
        "note": os.environ.get("MCPRACK_BENCH_NOTE", ""),
        "tasks": [{"name": n, "prompt": p} for n, p in todo]}, ensure_ascii=False, indent=1))
    rows, ids, total, count = [], {}, len(models) * len(todo) * repeat, 0
    for model in models:
        print(_("%s: loading the model…") % model, flush=True)
        warm = chat(url, token, model, "Odpověz jedním slovem: ahoj")  # not timed
        if warm["error"]:
            print("  " + warm["error"], flush=True)
        for name, prompt in todo:
            for rep in range(1, repeat + 1):
                r = {"model": model, "task": name, "rep": rep, **chat(url, token, model, prompt)}
                r["verdict"], r["note"] = judge(r)
                rows.append(r)
                with open(os.open(directory / "results.jsonl", os.O_WRONLY | os.O_CREAT | os.O_APPEND, 0o600), "a") as f:
                    f.write(json.dumps(r, ensure_ascii=False) + "\n")
                records(url, rows, ids)
                write_private(directory / "report.md", report(url, rows))
                count += 1
                print("%d/%d %s %s #%d: %s %.0f s" % (count, total, model, name, rep,
                      {"pass": _("passed"), "partial": _("partly"), "fail": _("failed")}.get(r["verdict"], _("not rated")),
                      r["total_ms"] / 1000), flush=True)
    print("\n" + table(rows))
    print("\n" + _("Finished. See Window → Benchmark results and Shared prompt → Results."), flush=True)

if __name__ == "__main__":
    try:
        if sys.argv[1:2] == ["--report"]:
            rebuild(Path(sys.argv[2]), sys.argv[3] if len(sys.argv) > 3 else "")
        else:
            run()
    except KeyboardInterrupt:
        sys.exit(130)
