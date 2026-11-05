#!/usr/bin/env python3
"""Per-crash-point results table, built from the raw crash logs.

usage: tools/crash_table.py [--update FILE] [append_dir] [create_dir]
       (defaults: crashlogs/append  crashlogs/create)

For every crash point N it reads
  boot1_N.log  "crashat: tick N = <where>"   where the power cut happened
  boot2_N.log  "recovering tail ..." lines    "recovered": blocks re-installed at boot
               "REPLAY r=.. count=.."         APPEND: copies of the payload
               "REPLAY r=.. exists=.."        CREATE: does the file exist
and prints one Markdown row per point, APPEND and CREATE side by side.
Nothing is typed in by hand. A point passes when the replay shows the effect
exactly once (APPEND count=1; CREATE r=0 exists=1).

With --update FILE the table between the lines
  <!-- crash-table:begin -->  and  <!-- crash-table:end -->
in FILE is replaced (for a typed report kept outside this tree). Without it
the table goes to stdout; tools/make_graphs.sh saves it as
crashlogs/crash_table.md.
Exit status is 1 if any point is missing or fails.
"""
import glob
import os
import re
import sys

args = sys.argv[1:]
update = None
if args and args[0] == "--update":
    update = args[1]
    args = args[2:]
append_dir = args[0] if len(args) > 0 else "crashlogs/append"
create_dir = args[1] if len(args) > 1 else "crashlogs/create"

BEGIN, END = "<!-- crash-table:begin -->", "<!-- crash-table:end -->"


def read(path):
    with open(path, errors="replace") as f:
        return f.read()


def points(d):
    """{N: (where, blocks recovered, r, copies-or-exists)}, and the NOCRASH point."""
    res, nocrash = {}, None
    for f in glob.glob(os.path.join(d, "boot1_*.log")):
        n = int(re.search(r"boot1_(\d+)\.log", f).group(1))
        b1 = read(f)
        if "NOCRASH" in b1:
            nocrash = n
            continue
        m = re.search(r"crashat: tick %d = (.*)" % n, b1)
        where = m.group(1).strip() if m else "?"
        b2path = os.path.join(d, "boot2_%d.log" % n)
        b2 = read(b2path) if os.path.exists(b2path) else ""
        rec = len(re.findall(r"^recovering tail", b2, re.M))
        m = re.search(r"REPLAY r=(-?\d+) (?:count|exists)=(-?\d+)", b2)
        res[n] = (where, rec, m.group(1) if m else "?", m.group(2) if m else "?")
    return dict(sorted(res.items())), nocrash


def label(where, seen):
    """'log_write (nothing on disk yet)' -> 'log_write #3' and so on."""
    short = [("log_write", "`log_write` call"),
             ("write_log", "log-block write"),
             ("COMMIT", "**COMMIT header** write"),
             ("install_trans", "home-block write"),
             ("CLEAR", "CLEAR header write"),
             ("after end_op", "return to user (reply lost)")]
    for key, name in short:
        if key in where:
            seen[key] = seen.get(key, 0) + 1
            numbered = key in ("log_write", "write_log", "install_trans")
            return name + (" #%d" % seen[key] if numbered else "")
    return where


app, app_end = points(append_dir)
cre, cre_end = points(create_dir)
if not app or not cre:
    sys.exit("no crash points found in %s / %s" % (append_dir, create_dir))

rows = ["| N | Power cut just before | APPEND: recovered, replay | CREATE: recovered, replay | Once? |",
        "|---:|---|---|---|---|"]
ok_all = True
seen = {}
for n in sorted(set(app) | set(cre)):
    a = app.get(n, ("?", 0, "?", "?"))
    c = cre.get(n, ("?", 0, "?", "?"))
    a_ok = a[3] == "1"
    c_ok = c[2] == "0" and c[3] == "1"
    ok_all = ok_all and a_ok and c_ok
    where = label(a[0], seen)
    if c[0] != a[0]:                       # the two sweeps differ at this point
        where += " (CREATE: %s)" % c[0]
    rows.append("| %d | %s | %d, `r=%s count=%s` | %d, `r=%s exists=%s` | %s |" % (
        n, where, a[1], a[2], a[3], c[1], c[2], c[3],
        "yes" if a_ok and c_ok else "**NO**"))
rows.append("")
rows.append("%d/%d APPEND and %d/%d CREATE points: exactly once. `NOCRASH` at "
            "N=%s (APPEND) and N=%s (CREATE), so no point was skipped. "
            "Logs: `%s/`, `%s/`." % (
                sum(1 for v in app.values() if v[3] == "1"), len(app),
                sum(1 for v in cre.values() if v[2] == "0" and v[3] == "1"), len(cre),
                app_end, cre_end, append_dir, create_dir))
table = "\n".join(rows)
ok_all = ok_all and app_end is not None and cre_end is not None

if update:
    text = read(update)
    if BEGIN not in text or END not in text:
        sys.exit("%s has no %s ... %s markers" % (update, BEGIN, END))
    head, rest = text.split(BEGIN, 1)
    tail = rest.split(END, 1)[1]
    with open(update, "w", newline="\n") as f:
        f.write(head + BEGIN + "\n" + table + "\n" + END + tail)
    print("updated the crash table in " + update)
else:
    print(table)
sys.exit(0 if ok_all else 1)
