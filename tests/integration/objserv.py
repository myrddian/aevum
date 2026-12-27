# Copyright (c) 2026 Enzo Reyes.
# Licensed under the GNU General Public License, version 3 or any later version.
# Distributed without warranty, including implied warranties of merchantability or fitness for a particular purpose.
# See LICENSE for the terms governing use, modification, and redistribution.

"""The object server beside the shell, /BIN/OBJSERV, through the class probe (objserv/class_probe.c) and
LIBOBJ. The classes of /SYS/CLASSES are listed and found from memory, a broken or doubled file costs only
its own class, at most 64 files are read, and the folder is read again on a rescan, during which the old
list still answers. Every rescan that is asked for at once is answered from a scan that began later. The
server outlives a caller that is killed, and its callers outlive the server: they get their answer from the
one that the kernel starts next. A watcher is given the list, its generation and the scan's first problem,
and is told of each change. /BIN/CLASSES prints the list, one class as its file and the count after a rescan.
An image whose BOOT.CFG names no service costs a program one wait. Each guest runs on its own copy of the
image, all at once."""

import base64
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from lisp_demos import Machine
from machine_slots import slot

BUILD = Path("build")
CLOCK = 16_000_000
SHIPPED = 25
LOG = "OBJSERV class error"


def valid(name, extra=""):
    return "CLASS=%s\nVERSION=1\nNAME=Fixture\nICON=file\nSERVER=program\nCODE=/BIN/EMACS\n%s" % (name, extra)


LONG = valid("long", "#")
FIXTURES = {
    "BAD.CLS": "CLASS=bad\n",
    "DUP1.CLS": valid("twin"),
    "DUP2.CLS": valid("twin"),
    "lower.cls": valid("lower"),
    "README.TXT": "Not a class file.\n",
    "LONG.CLS": LONG + "x" * (513 - len(LONG)),
    "NUL.CLS": valid("nul") + "\0",
    "ZRIVAL.CLS": valid("rival", "FILES=.SPR,.RIV\n"),
}
ERRORS = {  # logged by each scan of the fixtures
    "OBJSERV class error BAD.CLS:-1",
    "OBJSERV class error DUP1.CLS: duplicate",
    "OBJSERV class error DUP2.CLS: duplicate",
    "OBJSERV class error LONG.CLS:0",
    "OBJSERV class error NUL.CLS:-1",
    "OBJSERV class error ZRIVAL.CLS: duplicate",
}


# Records for the output of classes. The first has every value at its longest.
FIELDS = (
    {"CLASS": "ProcessClass-15", "VERSION": "65535", "NAME": "N" * 31, "ICON": "i" * 15, "SERVER": "process",
     "CODE": "/BIN/" + "C" * 90, "INTERFACES": ",".join("%015d" % i for i in range(3)) + ",abcdefghijklmno",
     "FILES": ".ABCDEFG,.HIJKLMN,.OPQRSTU,.VWX"},
    {"CLASS": "conprog", "VERSION": "2", "NAME": "Console program", "ICON": "file", "SERVER": "program",
     "RUN": "console", "CODE": "/BIN/EMACS"},
)


def step(m):
    """A quarter of a second, after which console 1 shows no error but the registry's own."""
    m.step(CLOCK // 4)
    assert not any("error" in line and LOG not in line for line in m.console()), m.console()


class Probe:
    """Runs the probe from the shell on console, its output redirected to a file of its own."""

    def __init__(self, m, console=1, step=step, scratch=None):
        self.m, self.console, self.step, self.runs = m, console, step, 0
        self.scratch = scratch  # a host folder for the checks' files

    def start(self, args, background=False):
        """Types the command and returns the file its output goes to."""
        self.runs += 1
        path = "/WORK/C%d.TXT" % self.runs
        self.m.tool("console_send", id=self.console,
                    text="/BIN/TST/CLASSES %s > %s%s\n" % (args, path, " &" if background else ""))
        return path

    def finish(self, path):
        for _ in range(240):
            self.step(self.m)
            try:
                data = base64.b64decode(self.m.tool("fs.read", path=path)["contentBase64"]).decode()
            except RuntimeError:
                continue
            if data.endswith("END\n"):
                out = data.splitlines()[:-1]
                assert not any(line.startswith("FAIL") for line in out), (path, out)
                return out
        raise AssertionError((path, self.m.tool("console_cells", id=self.console)["lines"]))

    def __call__(self, args):
        return self.finish(self.start(args))


def rows(probe):
    """The listed classes by name, each as (server, run, files)."""
    out = probe("list")
    found = {f[1]: (int(f[2]), int(f[3]), f[4] if len(f) > 4 else "") for f in (s.split() for s in out[:-1])}
    assert out[-1] == "COUNT %d" % len(found), out
    return found


def errors(m):
    """The registry's lines on console 1, which can follow the shell's prompt or have its greeting inside."""
    log = "\n".join(m.console()).replace("AEVUM shell. Type help for the commands.\n/> ", "")
    return [line[line.index(LOG):] for line in log.split("\n") if LOG in line]


def generation(probe, count, problem):
    """The list's generation, once a watch request has given its count and the scan's first problem."""
    out = probe("table")
    word, number, rest = out[0].split(" ", 2)
    assert len(out) == 1 and word == "TABLE" and rest == "%d %s" % (count, problem), out
    return int(number)


def all_passed(probe, verb, count):
    out = probe(verb)
    assert len(out) == count and all(line.startswith("PASS ") for line in out), out


def first_scan(m, probe):
    """Checked before anything else has scrolled the log away."""
    # A command typed while the scan still logs would have its echo cut in two by a logged line.
    m.await_state("the first scan's log", lambda _: ERRORS <= set(errors(m)))
    assert generation(probe, SHIPPED + 2, "Bad class file BAD.CLS") == 1
    log = errors(m)
    assert len(log) == len(ERRORS) and set(log) == ERRORS, m.console()


def listed(m, probe):
    found = rows(probe)
    assert len(found) == SHIPPED + 2 and not {"bad", "twin", "long", "nul"} & set(found), found
    assert found["sprite"][2] == ".SPR,.PX" and found["rival"][2] == ".RIV", found
    assert "lower" in found, found


def looked_up(m, probe):
    assert probe("find sprite") == ["FOUND sprite /BIN/PIXEL"]
    assert probe("find Sprite") == ["FIND -1"]
    all_passed(probe, "refuse", 5)


def second_server(m, probe):
    """Another OBJSERV finds the port taken and leaves the first one serving."""
    m.tool("console_send", id=1, text="objserv\n")
    m.await_state("a taken port", lambda lines: "OBJSERV: objects.v1 is taken" in lines)
    assert generation(probe, SHIPPED + 2, "Bad class file BAD.CLS") == 1


def from_memory(m, probe):
    """A new file counts only once the folder has been read again, not while it is."""
    assert probe("add late LATE.CLS") == ["ADDED"]
    assert probe("find late") == ["FIND -1"]
    assert probe("during") == ["COUNT %d" % (SHIPPED + 2)]
    assert probe("rescan") == ["RESCAN %d" % (SHIPPED + 3)]
    assert probe("find late") == ["FOUND late /BIN/EMACS"]
    assert probe("add bad BAD.CLS") == ["ADDED"]
    assert probe("rescan") == ["RESCAN %d" % (SHIPPED + 4)]
    assert probe("find bad") == ["FOUND bad /BIN/EMACS"]


def together(m, probe):
    """Rescans asked for at once, by more callers than the server has places for too."""
    assert probe("add again AGAIN.CLS") == ["ADDED"]
    paths = [probe.start("rescan", True), probe.start("rescan", True), probe.start("rescan")]
    assert [probe.finish(path) for path in paths] == [["RESCAN %d" % (SHIPPED + 5)]] * 3
    assert probe("add crowd CROWD.CLS") == ["ADDED"]
    assert probe("crowd") == ["CROWD %d" % (SHIPPED + 6)]


def overtaken(m, probe):
    """A rescan asked for during a scan is answered from the next, which finds what that one missed."""
    assert probe("overtake") == ["RESCAN %d" % (SHIPPED + 7)]


def orphan(m, probe):
    assert probe("orphan") == ["ORPHANED"]
    assert probe("find sprite") == ["FOUND sprite /BIN/PIXEL"]
    assert not any("RESCAN" in line for line in m.console()), m.console()


def watched(m, probe):
    before = generation(probe, SHIPPED + 7, "Bad class file DUP1.CLS")
    all_passed(probe, "watch", 5)
    assert generation(probe, SHIPPED + 7, "Bad class file DUP1.CLS") == before + 2


def killed(m, probe):
    """The next server answers, a program that was waiting as well as one that asks at once."""
    assert probe("kill") == ["KILLED"]
    assert probe("find sprite") == ["FOUND sprite /BIN/PIXEL"]
    assert generation(probe, SHIPPED + 7, "Bad class file DUP1.CLS") == 1
    assert probe("kill rescan") == ["KILLED"]
    assert any("RESCAN %d" % (SHIPPED + 7) in line for line in m.console()), m.console()


def scan_lost(m, probe):
    """A scan thread that ends early costs its caller an error. The one that waits for the next scan gets
    that, the list stays in use and a later rescan works."""
    before = generation(probe, SHIPPED + 7, "Bad class file DUP1.CLS")
    assert probe("lose") == ["LOST", "PASS find_goes_on"]
    answers = [line[line.index("RESCAN"):] for line in m.console() if "RESCAN" in line]
    assert answers[-2:] == ["RESCAN -5", "RESCAN %d" % (SHIPPED + 7)], m.console()
    assert probe("rescan") == ["RESCAN %d" % (SHIPPED + 7)]
    assert probe("find sprite") == ["FOUND sprite /BIN/PIXEL"]
    assert generation(probe, SHIPPED + 7, "Bad class file DUP1.CLS") == before + 2


def suffix(m, probe):
    """A class whose suffix is taken is valid and loaded without it."""
    assert not errors(m), m.console()
    generation(probe, SHIPPED, "")
    assert probe("add rival ZRIVAL.CLS .SPR,.RIV") == ["ADDED"]
    assert probe("rescan") == ["RESCAN %d" % (SHIPPED + 1)]
    generation(probe, SHIPPED + 1, "Suffix taken: ZRIVAL.CLS")
    assert rows(probe)["rival"][2] == ".RIV"
    assert errors(m) == [LOG + " ZRIVAL.CLS: duplicate"], m.console()


def limit(m, probe):
    """The 64 files read come before ZRIVAL.CLS in name order."""
    assert probe("fill 64") == ["FILLED"]
    assert probe("rescan") == ["RESCAN 64"]
    generation(probe, 64, "Over 64 classes")
    assert errors(m)[1:] == [LOG + ": Over 64 classes"], m.console()
    found = set(rows(probe))
    assert {"z%02d" % i for i in range(64 - SHIPPED)} <= found and "z%02d" % (64 - SHIPPED) not in found, found


def empty(m, probe):
    assert probe("clear") == ["CLEARED"]
    assert probe("rescan") == ["RESCAN 0"]
    generation(probe, 0, "No classes in /SYS/CLASSES")
    assert errors(m)[2:] == [LOG + ": No classes in /SYS/CLASSES"], m.console()
    assert probe("list") == ["COUNT 0"]


def unreadable(m, probe):
    """A folder that cannot be listed, here because it is a file, is no empty one."""
    assert probe("block") == ["BLOCKED"]
    assert probe("rescan") == ["RESCAN 0"]
    generation(probe, 0, "Cannot read /SYS/CLASSES")
    assert errors(m)[3:] == [LOG + ": /SYS/CLASSES -4"], m.console()


def absent(m, probe):
    assert probe("absent") == ["FIND -100 waited", "FIND -100 at once"]
    assert not any("service" in line or "OBJSERV" in line for line in m.console()), m.console()


def classes(m, *args):
    """/BIN/CLASSES, run beside the shell: its exit code and output."""
    result = m.tool("guest.run", path="/BIN/CLASSES", args=list(args))
    assert not result["truncated"] and not result["timedOut"], result
    return result["exitCode"], result["output"]


def shipped_records():
    """The keys of each class file of the image, in the files' name order."""
    return [dict(line.split("=", 1) for line in path.read_text().splitlines())
            for path in sorted(Path("system/classes").glob("*.CLS"))]


def command_lists(m, probe):
    rows = ["%-16s%-8s%s" % (keys["CLASS"], keys["SERVER"], keys.get("CODE", "-")) for keys in shipped_records()]
    assert len(rows) == SHIPPED
    assert classes(m) == (0, "".join(row + "\n" for row in rows) + "%d classes\n" % SHIPPED)
    assert classes(m, "--rescan") == (0, "%d classes\n" % SHIPPED)


def describes(m, probe, keys):
    """The class is printed as a class file that the parser takes."""
    order = "CLASS VERSION NAME ICON SERVER RUN CODE INTERFACES FILES".split()
    text = "".join("%s=%s\n" % (key, keys[key]) for key in order if key in keys)
    assert classes(m, keys["CLASS"]) == (0, text)
    printed = Path(probe.scratch) / "PRINTED.CLS"
    printed.write_text(text)
    subprocess.run([BUILD / "class-file-test", printed], check=True, stdout=subprocess.DEVNULL)


def command_describes(m, probe):
    """A program's class, an app's without a name and a desktop's without code."""
    shipped = {keys["CLASS"]: keys for keys in shipped_records()}
    for name in ("sprite", "Button", "console"):
        describes(m, probe, shipped[name])


def command_shows_fields(m, probe):
    """Both forms of the output with a process, a console program and the longest value of every key."""
    out = classes(m)[1].splitlines()
    assert out[-1] == "%d classes" % (SHIPPED + len(FIELDS)), out
    for keys in FIELDS:
        assert "%-16s%-8s%s" % (keys["CLASS"], keys["SERVER"], keys["CODE"]) in out, out
        describes(m, probe, keys)


def command_refuses(m, probe):
    for name in ("nope", "Sprite", "a-name-of-more-than-fifteen-bytes"):
        assert classes(m, name) == (1, "classes: no class %s\n" % name)
    for args in (["--bad"], ["-r"], ["sprite", "console"]):
        assert classes(m, *args) == (1, "usage: classes [NAME | --rescan]\n"), args
    m.tool("console_send", id=1, text="classes nope\n")
    m.await_state("the shell's run", lambda lines: "classes: no class nope" in lines and "exit 1" in lines)


def command_beside_a_problem(m, probe):
    """The first problem goes to the system console, so a rescan still prints only the count."""
    assert classes(m, "--rescan") == (0, "%d classes\n" % (SHIPPED + 7))


def command_unserved(m, probe):
    for args in ([], ["sprite"], ["--rescan"]):
        assert classes(m, *args) == (1, "classes: no object server\n"), args


def image(tmp, base, name, fixtures):
    """A copy of the image base with the probe and fixtures on it."""
    disk = Path(tmp) / name
    shutil.copyfile(base, disk)
    files = {BUILD / "class-probe": "/BIN/TST/CLASSES"}
    for file, data in fixtures.items():
        source = Path(tmp) / file
        source.write_bytes(data.encode())
        files[source] = "/SYS/CLASSES/" + file
    for source, target in files.items():
        subprocess.run([BUILD / "aevum-disk", disk, "put", source, target], check=True)
    return disk


def no_service(disk):
    """The image as it was before OBJSERV: a BOOT.CFG with no SERVICE= line."""
    config = disk.with_suffix(".cfg")
    config.write_text("SESSION=/BIN/SHELL\n")
    subprocess.run([BUILD / "aevum-disk", disk, "write", config, "/SYS/BOOT.CFG"], check=True)


GUESTS = {
    "broken": (FIXTURES, (first_scan, listed, looked_up, second_server, from_memory, together, overtaken, orphan,
                          watched, killed, scan_lost, command_beside_a_problem)),
    "shipped": ({}, (command_lists, command_describes, command_refuses, suffix, limit, empty, unreadable)),
    "fields": ({"FIELD%d.CLS" % i: "".join("%s=%s\n" % pair for pair in keys.items())
                for i, keys in enumerate(FIELDS)}, (command_shows_fields,)),
    "alone": ({}, (absent, command_unserved)),
}


def run(tmp, name):
    fixtures, checks = GUESTS[name]
    folder = Path(tmp) / name
    folder.mkdir()
    disk = image(folder, BUILD / "shell.img", "disk.img", fixtures)
    if name == "alone":
        no_service(disk)
    with slot(), Machine(BUILD / "aevum-mcp", BUILD / "kernel.c32n", disk, "--disk-volatile",
                         "--graphics", "v2") as m:
        m.await_state("the prompt", lambda lines: any(line.startswith("/>") for line in lines))
        probe = Probe(m, scratch=folder)
        for check in checks:
            check(m, probe)
            print("objserv: %s passed" % check.__name__, flush=True)


def main():
    names = sys.argv[1:] or list(GUESTS)
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(len(names)) as pool:
        for done in [pool.submit(run, tmp, name) for name in names]:
            done.result()


if __name__ == "__main__":
    main()

# SPDX-FileCopyrightText: 2026 Enzo Reyes
# SPDX-License-Identifier: GPL-3.0-or-later
