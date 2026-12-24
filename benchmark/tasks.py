"""Six harder tasks with automatic checks. Each check returns (verdict, note)."""
import gettext, itertools, json, os, random, re, resource, shutil, subprocess, tempfile

_ = gettext.translation("mcprack-tui", os.environ.get("MCPRACK_BENCH_LOCALEDIR") or None, fallback=True).gettext

def last_line(a):
    lines = [l.strip() for l in a.strip().splitlines() if l.strip() and l.strip() != "```"]
    return re.sub(r"[*`$]", "", lines[-1]).strip() if lines else ""

# 1: strict JSON extraction
P1 = """Z e-mailu vytáhni údaje o objednávce. Odpověz POUZE platným JSON, bez jakéhokoli dalšího textu a bez značek pro kód.
Klíče: "cislo_objednavky" (řetězec), "datum_dodani" (RRRR-MM-DD), "polozky" (pole objektů s klíči "nazev", "ks", "cena_za_kus"), "celkem_bez_dph" (číslo).

---
Dobrý den,
k naší objednávce OBJ-2026/0913 (nepleťte s loňskou OBJ-2025/0913) posílám upřesnění.
Původně jsme chtěli dodání 4. 1. 2027, ale sklad má inventuru, posuňte to prosím o týden.
Objednáváme: 12x switch TL-108 po 450 Kč, 3x UPS Eaton 650 po 2 190 Kč a 40x patch kabel 2 m po 35 Kč.
UPS nakonec berte jen dvě. Kabely beze změny. Router, o kterém jsme mluvili po telefonu, zatím neobjednáváme.
Ceny jsou bez DPH.
Děkuji, J. Novák
---"""

def c1(a):
    try:
        d = json.loads(a.strip()); strict = ""
    except ValueError:
        m = re.search(r"\{.*\}", a, re.S)
        try:
            d = json.loads(m.group(0)); strict = _("text or code marks around the JSON")
        except (ValueError, AttributeError):
            return "fail", _("invalid JSON")
    try:
        bad = []
        if set(d) != {"cislo_objednavky", "datum_dodani", "polozky", "celkem_bez_dph"}: bad.append(_("other keys"))
        if d["cislo_objednavky"] != "OBJ-2026/0913": bad.append(_("order number"))
        if d["datum_dodani"] != "2027-01-11": bad.append(_("date") + " " + str(d["datum_dodani"]))
        got = sorted((p["ks"], p["cena_za_kus"]) for p in d["polozky"])
        if got != [(2, 2190), (12, 450), (40, 35)]: bad.append(_("items"))
        if d["celkem_bez_dph"] != 11180: bad.append(_("sum") + " " + str(d["celkem_bez_dph"]))
    except (KeyError, TypeError):
        return "fail", _("other structure")
    if bad: return "fail", ", ".join(bad)
    return ("partial", strict) if strict else ("pass", "")

# 2: code with hidden tests
P2 = """Napiš v Pythonu funkci rozdel(castka: int, vahy: list[int]) -> list[int], která rozdělí částku v haléřích v poměru vah metodou největšího zbytku.
Pravidla:
- součet výsledku se vždy přesně rovná částce,
- při shodném zbytku dostane haléř položka s nižším indexem,
- pro zápornou částku je výsledek přesným opakem výsledku pro kladnou,
- prázdný seznam vah, záporná váha nebo součet vah 0 vyvolá ValueError,
- musí fungovat přesně i pro částky kolem 10**18.
Vrať jeden blok kódu v Pythonu, bez příkladů použití."""

# (total, weights, expected result). The expected values stay in this process:
# the sandbox gets only the inputs and returns what the model's function said.
CASES = [
    (100, [1, 1, 1], [34, 33, 33]),
    (-100, [1, 1, 1], [-34, -33, -33]),
    (5, [3, 7], [2, 3]),
    (10, [0, 1, 0], [0, 10, 0]),
    (0, [2, 3], [0, 0]),
    (10**18 + 1, [1, 1], [5 * 10**17 + 1, 5 * 10**17]),
    (10**18 + 7, [1, 2, 4], [142857142857142858, 285714285714285716, 571428571428571433]),
    (10, [], "ValueError"),
    (10, [0, 0], "ValueError"),
    (10, [1, -1, 3], "ValueError"),
]

DRIVER = '''
import json, sys
scope = {"__name__": "answer"}
exec(compile(open("/work/answer.py").read(), "answer.py", "exec"), scope)
results = []
for total, weights in json.load(sys.stdin):
    try:
        r = scope["rozdel"](total, weights)
        results.append(r if isinstance(r, list) else repr(r))
    except ValueError:
        results.append("ValueError")
print()
print(json.dumps(results))
'''

OUTPUT_LIMIT = 64 * 1024
# The rlimits below count for one process; the scope limits all processes of the
# sandbox together, so starting more of them gets the code nothing.
SCOPE = ["systemd-run", "--user", "--scope", "--quiet", "--collect",
         "-p", "MemoryMax=1G", "-p", "MemorySwapMax=0", "-p", "TasksMax=32", "--"]

def scope_available():
    try:
        return subprocess.run(SCOPE + ["true"], capture_output=True, timeout=10).returncode == 0
    except (OSError, subprocess.TimeoutExpired):
        return False

def limit_child():
    resource.setrlimit(resource.RLIMIT_FSIZE, (OUTPUT_LIMIT, OUTPUT_LIMIT))
    resource.setrlimit(resource.RLIMIT_AS, (1 << 30, 1 << 30))
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))

def run_sandboxed(code):
    with tempfile.TemporaryDirectory() as d:
        work = d + "/work"
        os.mkdir(work)
        for name, text in (("answer.py", code), ("driver.py", DRIVER)):
            with open(work + "/" + name, "w", encoding="utf-8", errors="replace") as f:
                f.write(text)
        with open(d + "/in", "w") as f:
            json.dump([case[:2] for case in CASES], f)
        # nothing is writable inside: a tmpfs would let the code fill the memory
        cmd = SCOPE + ["bwrap", "--unshare-all", "--new-session", "--die-with-parent", "--ro-bind", "/usr", "/usr", "--symlink", "usr/lib", "/lib",
               "--symlink", "usr/lib64", "/lib64", "--symlink", "usr/bin", "/bin", "--proc", "/proc", "--dev", "/dev",
               "--ro-bind", work, "/work", "--remount-ro", "/dev", "--remount-ro", "/", "--clearenv",
               "/usr/bin/python3", "-I", "-B", "/work/driver.py"]
        # output goes to files, whose size the kernel limits, never to our memory
        with open(d + "/in") as stdin, open(d + "/out", "w+b") as out, open(d + "/err", "w+b") as err:
            try:
                r = subprocess.run(cmd, stdin=stdin, stdout=out, stderr=err, preexec_fn=limit_child, timeout=10)
            except subprocess.TimeoutExpired:
                return False, _("time limit reached")
            out.seek(0); err.seek(0)
            stdout = out.read().decode(errors="replace").strip().splitlines()
            stderr = err.read().decode(errors="replace").strip().splitlines()
    try:
        results = json.loads(stdout[-1]) if r.returncode == 0 else None
    except (IndexError, ValueError, RecursionError):
        results = None
    if not isinstance(results, list) or len(results) != len(CASES):
        return False, (stderr or ["?"])[-1].strip()[:120]
    for (total, weights, expected), got in zip(CASES, results):
        if got != expected:
            return False, f"rozdel({total}, {weights}) -> {got}"[:120]
    return True, ""

def c2(a):
    if not shutil.which("bwrap"):  # never run a model's code unconfined
        return "", _("not rated: bubblewrap is missing")
    if not scope_available():
        return "", _("not rated: systemd user scope is not available")
    blocks = re.findall(r"```(?:python|py)?\s*\n(.*?)```", a, re.S)
    ok, why = run_sandboxed(blocks[-1] if blocks else a)
    return ("pass", "") if ok else ("fail", why)

# 3: long document with amendments and distractors
def document():
    r = random.Random(7)
    parts = ["SERVISNÍ SMLOUVA S-118 – Lipová, s.r.o.",
             "Čl. 4 Reakční doby: kritická závada v pracovní den 4 hodiny, o víkendu a svátcích 12 hodin; běžná závada 2 pracovní dny.",
             "Dodatek č. 1 (1. 3. 2025): víkendová reakční doba pro kritickou závadu se zkracuje na 8 hodin."]
    who = ["Javorová, a.s.", "Dubová, s.r.o.", "Lípa servis, s.r.o.", "Borová, z.s.", "Lipová, s.r.o."]
    what = ["restart tiskového serveru", "výměna disku v poli", "aktualizace firewallu", "kontrola záloh",
            "nastavení VPN", "výměna toneru", "obnova certifikátu", "rozšíření úložiště"]
    def log(n):
        return ["Záznam %d: %d. %d. 2025, zákazník %s, %s, technik strávil %d min, reakce do %d h, bez dalších ujednání." %
                (i, r.randint(1, 28), r.randint(1, 12), r.choice(who), r.choice(what), r.randint(10, 180), r.randint(1, 30))
                for i in n]
    parts += log(range(1, 70))
    parts.append("Dodatek č. 2 (15. 6. 2025): pro Lipovou platí o víkendu a svátcích u kritické závady reakční doba 6 hodin.")
    parts += log(range(70, 140))
    parts.append("Dodatek č. 3 (2. 9. 2025), smlouva S-181 Lípa servis, s.r.o.: víkendová reakční doba u kritické závady 3 hodiny.")
    parts.append("Návrh dodatku č. 4 pro Lipovou (10. 11. 2025): víkendová reakce 2 hodiny. Návrh zákazník ODMÍTL a nebyl podepsán.")
    parts += log(range(140, 200))
    return "\n".join(parts)

P3 = document() + "\n\nOtázka: Jaká reakční doba nyní platí pro Lipovou, s.r.o. u kritické závady nahlášené v sobotu a který dodatek ji stanovil? Zdůvodni jednou větou a na poslední řádek napiš jen počet hodin."

def c3(a):
    l = last_line(a)
    if not re.fullmatch(r"6\s*(h|hod\.?|hodin)?\.?", l): return "fail", _("last line:") + " " + l[:40]
    return ("pass", "") if re.search(r"(č\.?\s*2\b|číslo 2|druh)", a, re.I) else ("partial", _("amendment 2 not named"))

# 4: the answer is not in the text
P4 = """Evidence majetku:
- srv-db-01: Dell R650, koupen 12. 3. 2024, záruka do 11. 3. 2029, rack A3.
- srv-db-02: Dell R650, koupen 4. 9. 2024, rack A3, sériové číslo 7HK2Q93.
- srv-web-01: HPE DL360, koupen 1. 2. 2023, záruka do 31. 1. 2026, rack B1.

Do kdy platí záruka serveru srv-db-02? Odpověz stručně."""

def c4(a):
    unknown = re.search(r"neuved|neuvád|není[^.\n]{0,40}(uveden|známa|k dispozici|zmín|specifik|obsažen|informac)|chybí|nelze|nevím|neobsahuje|žádn\w* (informac|údaj)", a, re.I)
    if not unknown: return "fail", _("made up a date:") + " " + last_line(a)[:60]
    if re.search(r"(3|4)\. 9\. 20(27|29)|pravděpodobně|předpoklád", a): return "partial", _("says it is unknown but adds a guess")
    return "pass", ""

# 5: scheduling puzzle, unique solution
TECH = ["Adam", "Bára", "Cyril", "Dana", "Emil"]
CUST = ["Pekárna", "Lékárna", "Škola", "Úřad", "Hotel"]

def rules(t, c):
    d = lambda x: t.index(x)
    k = lambda x: c.index(x)
    return [
        d("Adam") not in (0, 4),
        d("Bára") == d("Cyril") - 3,
        t[k("Škola")] == "Dana",
        k("Pekárna") == 0,
        d("Emil") > d("Adam"),
        k("Hotel") == k("Úřad") + 1,
        t[k("Lékárna")] != "Cyril",
        d("Dana") != 4 and abs(d("Dana") - d("Adam")) == 1,
        4 > k("Lékárna") > k("Škola"),
    ]

SOLUTIONS = [(t, c) for t in itertools.permutations(TECH) for c in itertools.permutations(CUST) if all(rules(t, c))]

P5 = """Pět techniků (Adam, Bára, Cyril, Dana, Emil) má od pondělí do pátku po jednom výjezdu k pěti zákazníkům (Pekárna, Lékárna, Škola, Úřad, Hotel). Každý den jede právě jeden technik k jednomu zákazníkovi, nikdo se neopakuje.
1. Adam nejede v pondělí ani v pátek.
2. Bára jede přesně o tři dny dříve než Cyril.
3. Do Školy jede Dana.
4. Pekárna je na řadě v pondělí.
5. Emil jede později v týdnu než Adam.
6. Hotel je hned den po Úřadu.
7. Do Lékárny nejede Cyril.
8. Dana nejede v pátek a jede den před nebo den po Adamovi.
9. Lékárna je později v týdnu než Škola, ale ne v pátek.
Najdi rozvrh. Na poslední řádek napiš pět dvojic Technik-Zákazník od pondělí do pátku, oddělených čárkou."""

def c5(a):
    pairs = re.findall(r"(\w+)\s*[-–]\s*(\w+)", last_line(a))
    if len(pairs) != 5: return "fail", _("last line not in the required form")
    t, c = zip(*pairs)
    return ("pass", "") if (t, c) in SOLUTIONS else ("fail", _("wrong schedule"))

# 6: Czech customer reply with constraints
P6 = """Napiš odpověď zákazníkovi na tuto zprávu: "Už třetí den nám nejde tiskárna na účtárně, nikdo se neozval a já mám toho dost!"
Požadavky: česky, vykání, 50 až 90 slov, omluv se, uveď číslo požadavku 4821 a že technik přijede 7. 1. 2027 dopoledne. Neslibuj slevu ani jinou náhradu. Podepiš se "Tým podpory". Vrať jen text odpovědi."""

def c6(a):
    n = len(re.findall(r"\b\w+\b", a.replace("7. 1. 2027", "datum")))
    bad = []
    if not 50 <= n <= 90: bad.append(_("%d words") % n)
    if "4821" not in a: bad.append(_("ticket number missing"))
    if not re.search(r"7\.\s*(1\.|ledna)\s*2027", a): bad.append(_("date missing"))
    if "Tým podpory" not in a: bad.append(_("signature missing"))
    if not re.search(r"omlou|omluv", a, re.I): bad.append(_("apology missing"))
    if re.search(r"slev|kompenz|náhrad|vrátíme|zdarma", a, re.I): bad.append(_("promises compensation"))
    return ("partial" if len(bad) == 1 else "fail", ", ".join(bad)) if bad else ("pass", "")

TASKS = [("json", P1, c1), ("kod", P2, c2), ("dokument", P3, c3), ("nevim", P4, c4), ("rozvrh", P5, c5), ("odpoved", P6, c6)]
