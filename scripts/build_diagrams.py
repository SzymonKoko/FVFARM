"""
Generuje schematy do materiałów nauki: nauka/diagrams/*.svg

Czysty Python (bez dodatkowych bibliotek) - każdy schemat to kilka prostokątów i strzałek
o ręcznie dobranych współrzędnych. SVG ma wbudowany jasny i ciemny motyw
(prefers-color-scheme), więc wygląda dobrze i na GitHubie, i w wersji HTML.

Uruchomienie:  python scripts/build_diagrams.py
(build_html.py wywołuje go automatycznie)
"""
import html
import pathlib

OUT = pathlib.Path(__file__).resolve().parent.parent / "nauka" / "diagrams"

FONT = 'system-ui,-apple-system,"Segoe UI",Roboto,sans-serif'
MONO = 'ui-monospace,"Cascadia Mono",Consolas,"DejaVu Sans Mono",monospace'

# kolory: (wypełnienie, obramowanie) - jasny / ciemny motyw
KINDS = {
    "proc":  (("#eaf2fb", "#1d5fa8"), ("#13263b", "#7cb3f0")),   # proces systemu
    "sup":   (("#eeeefc", "#4338ca"), ("#1d1c3d", "#a5a3f5")),   # nadzorca
    "ipc":   (("#fdf3e3", "#b45309"), ("#33240f", "#f59e0b")),   # obiekt IPC
    "ext":   (("#f3f1ec", "#6b7280"), ("#1f2329", "#9aa3ad")),   # program zewnętrzny
    "net":   (("#e7f5f3", "#0f766e"), ("#0f2a27", "#4fd1c5")),   # jądro / sieć
    "ok":    (("#e9f6ec", "#1a7f37"), ("#12291b", "#56d364")),
    "bad":   (("#fdecec", "#b42318"), ("#3a1616", "#f87171")),
    "state": (("#ffffff", "#374151"), ("#171a1f", "#c9d1d9")),
    "cellf": (("#fbd9a5", "#b45309"), ("#5a3b0c", "#f59e0b")),
    "m2":    (("#fde2e2", "#b42318"), ("#3a1616", "#f87171")),
    "m1":    (("#fdf0d5", "#b45309"), ("#33240f", "#f59e0b")),
    "band":  (("#f7f6f2", "#d6d2c8"), ("#1b1e24", "#2f3540")),
}
EDGES = {  # kolor linii: jasny / ciemny
    "def":  ("#4b5563", "#9aa3ad"),
    "data": ("#b45309", "#f59e0b"),
    "mq":   ("#7c3aed", "#b794f6"),
    "sig":  ("#c2410c", "#fb923c"),
    "sem":  ("#1d5fa8", "#7cb3f0"),
    "net":  ("#0f766e", "#4fd1c5"),
    "ok":   ("#1a7f37", "#56d364"),
    "bad":  ("#b42318", "#f87171"),
}
DASHED_KINDS = {"ext", "band"}


def style() -> str:
    light, dark = [], []
    for k, (lt, dk) in KINDS.items():
        light.append(f".k-{k}{{fill:{lt[0]};stroke:{lt[1]}}}")
        dark.append(f".k-{k}{{fill:{dk[0]};stroke:{dk[1]}}}")
    for k, (lt, dk) in EDGES.items():
        light.append(f".e-{k}{{stroke:{lt}}} .h-{k}{{fill:{lt}}} .c-{k}{{fill:{lt}}}")
        dark.append(f".e-{k}{{stroke:{dk}}} .h-{k}{{fill:{dk}}} .c-{k}{{fill:{dk}}}")
    return f"""
.bg{{fill:#ffffff}}
rect,polygon{{stroke-width:1.5}}
.k-ext,.k-band{{stroke-dasharray:5 4}}
.t{{font:600 14px {FONT};fill:#1f2328}}
.s{{font:12px {FONT};fill:#5b6470}}
.m{{font-family:{MONO};font-size:13px}}
.sm{{font-family:{MONO};font-size:11.5px}}
.h1{{font:700 15px {FONT};fill:#1f2328}}
.lbl{{font:12px {FONT};fill:#374151;paint-order:stroke;stroke:#ffffff;stroke-width:4px;stroke-linejoin:round}}
.e{{fill:none;stroke-width:1.6}}
.dash{{stroke-dasharray:6 4}}
.life{{stroke:#9aa3ad;stroke-width:1.2;stroke-dasharray:4 4}}
.axis{{stroke:#4b5563;stroke-width:1.4;fill:none}}
{' '.join(light)}
@media (prefers-color-scheme: dark) {{
.bg{{fill:#171a1f}}
.t,.h1{{fill:#e6e6e3}}
.s{{fill:#9aa3ad}}
.lbl{{fill:#c9d1d9;stroke:#171a1f}}
.axis{{stroke:#9aa3ad}}
{' '.join(dark)}
}}"""


class Diagram:
    def __init__(self, name: str, w: int, h: int, title: str):
        self.name, self.w, self.h, self.title = name, w, h, title
        self.parts: list[str] = []

    # ---- elementy ----
    def rect(self, x, y, w, h, kind="state", r=8):
        self.parts.append(f'<rect class="k-{kind}" x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}"/>')

    def text(self, x, y, s, cls="s", anchor="middle", color=None):
        c = f" c-{color}" if color else ""
        self.parts.append(f'<text class="{cls}{c}" x="{x}" y="{y}" text-anchor="{anchor}">{html.escape(s)}</text>')

    def box(self, x, y, w, h, title, sub="", kind="proc", mono=False, r=8):
        """Prostokąt z tytułem i opcjonalnymi liniami opisu (oddzielonymi \\n)."""
        self.rect(x, y, w, h, kind, r)
        subs = [s for s in sub.split("\n") if s] if sub else []
        total = 17 + 15 * len(subs)
        base = y + (h - total) / 2 + 13
        self.text(x + w / 2, base, title, "t m" if mono else "t")
        for i, s in enumerate(subs):
            self.text(x + w / 2, base + 17 + 15 * i, s)

    def diamond(self, cx, cy, w, h, title, sub="", kind="sup"):
        pts = f"{cx},{cy - h / 2} {cx + w / 2},{cy} {cx},{cy + h / 2} {cx - w / 2},{cy}"
        self.parts.append(f'<polygon class="k-{kind}" points="{pts}"/>')
        if sub:
            self.text(cx, cy - 1, title, "t")
            self.text(cx, cy + 14, sub)
        else:
            self.text(cx, cy + 5, title, "t")

    def line(self, pts, kind="def", dashed=False):
        self.arrow(pts, kind, dashed=dashed, head=False)

    def arrow(self, pts, kind="def", label=None, at=None, anchor="middle",
              both=False, dashed=False, head=True):
        d = " ".join(f"{'M' if i == 0 else 'L'}{x},{y}" for i, (x, y) in enumerate(pts))
        cls = f"e e-{kind}" + (" dash" if dashed else "")
        marks = ""
        if head:
            marks += f' marker-end="url(#a-{kind})"'
        if both:
            marks += f' marker-start="url(#a-{kind})"'
        self.parts.append(f'<path class="{cls}" d="{d}"{marks}/>')
        if label:
            if at is None:   # środek najdłuższego odcinka, trochę nad linią
                segs = list(zip(pts, pts[1:]))
                (x1, y1), (x2, y2) = max(segs, key=lambda s: abs(s[0][0] - s[1][0]) + abs(s[0][1] - s[1][1]))
                at = ((x1 + x2) / 2, (y1 + y2) / 2 - 7 if y1 == y2 else (y1 + y2) / 2 + 4)
            for i, part in enumerate(label.split("\n")):
                self.text(at[0], at[1] + 15 * i, part, "lbl", anchor)

    # ---- zapis ----
    def svg(self) -> str:
        markers = "".join(
            f'<marker id="a-{k}" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" '
            f'orient="auto-start-reverse"><path class="h-{k}" d="M0,0 L10,5 L0,10 z"/></marker>'
            for k in EDGES)
        return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" '
                f'viewBox="0 0 {self.w} {self.h}" role="img" aria-label="{html.escape(self.title)}">\n'
                f'<title>{html.escape(self.title)}</title>\n<style>{style()}\n</style>\n'
                f'<defs>{markers}</defs>\n'
                f'<rect class="bg" x="0" y="0" width="{self.w}" height="{self.h}" rx="12"/>\n'
                + "\n".join(self.parts) + "\n</svg>\n")

    def save(self):
        OUT.mkdir(parents=True, exist_ok=True)
        (OUT / f"{self.name}.svg").write_text(self.svg(), encoding="utf-8", newline="\n")
        print(f"  diagrams/{self.name}.svg")


def legend(d: Diagram, y: int, items):
    """items: lista ('box', kind, opis) albo ('edge', kind, opis, dashed)."""
    x = 30
    for it in items:
        if it[0] == "box":
            d.rect(x, y - 11, 26, 16, it[1], 4)
            d.text(x + 34, y + 1, it[2], anchor="start")
        else:
            d.arrow([(x, y - 3), (x + 28, y - 3)], it[1], dashed=it[3] if len(it) > 3 else False)
            d.text(x + 36, y + 1, it[2], anchor="start")
        x += 44 + 6.4 * len(it[2])


# =====================================================================================
# 00 - architektura
# =====================================================================================
def architektura():
    d = Diagram("architektura", 980, 900, "Architektura systemu farmy PV")
    # źródła danych
    d.box(40, 40, 170, 56, "pvsim", "symulator czujników", "ext")
    d.box(250, 40, 150, 56, "pvsim -u", "czujniki przez sieć", "ext")
    d.box(250, 140, 150, 56, "P9 netgw", "UDP + podpis HMAC", "proc")
    d.arrow([(325, 96), (325, 140)], "net", "UDP :5555", at=(333, 123), anchor="start")
    d.box(60, 250, 300, 60, "bufor cykliczny – 16 miejsc", "semafory: mutex · empty · full", "ipc")
    d.arrow([(125, 96), (125, 250)], "data", "ring_put_timed", at=(133, 180), anchor="start")
    d.arrow([(325, 196), (325, 250)], "data", "ring_put", at=(333, 228), anchor="start")
    d.box(110, 360, 200, 56, "P1 sensors", "konsument bufora", "proc")
    d.arrow([(210, 310), (210, 360)], "data", "ring_get", at=(218, 340), anchor="start")

    # pamięć dzielona
    d.rect(560, 40, 380, 360, "ipc", 10)
    d.text(750, 66, "pamięć dzielona /pv_shm", "h1")
    d.text(750, 84, "struktura pv_shm_t – widoczna we wszystkich procesach")
    rows = [("meas[ ], meas_ok[ ]", "pomiary (pisze P1)"),
            ("mode, admin_limit", "tryb, limit (P8)"),
            ("gcb, inv[ ], trk, fan", "wyniki P2–P5"),
            ("alarm, cond", "poziom alarmu (P7)"),
            ("energy_wh", "licznik energii (P6)"),
            ("proc[ ]", "tablica procesów"),
            ("notify[ ], ring", "semafory nienazwane")]
    for i, (a, b) in enumerate(rows):
        d.text(585, 118 + 27 * i, a, "t sm", "start")
        d.text(915, 118 + 27 * i, b, "s", "end")
    d.box(585, 312, 330, 52, "semafor nazwany /pv_state", "lock_state() / unlock_state()", "sup")
    d.arrow([(310, 380), (560, 380)], "def", "zapis meas[ ] pod lock_state()", at=(435, 372))

    # sterowniki
    d.rect(55, 470, 870, 86, "band", 12)
    for i, (t, s) in enumerate([("P2 grid", "stycznik GCB"), ("P3 inverter", "automat stanów"),
                                ("P4 tracker", "wiatr → STOW"), ("P5 thermal", "wentylator, derating"),
                                ("P6 energy", "co 1 s, zapis do pliku")]):
        d.box(75 + 170 * i, 487, 150, 52, t, s, "proc")
    d.line([(210, 416), (210, 455)], "sem")
    d.line([(150, 455), (660, 455)], "sem")
    for cx in (150, 320, 490, 660):
        d.arrow([(cx, 455), (cx, 487)], "sem")
    d.text(222, 447, "sem_post(notify[i]) – „są nowe dane”", "lbl", "start")
    d.arrow([(870, 400), (870, 470)], "def", "odczyt / zapis\npod lock_state()", at=(860, 428), anchor="end", both=True)

    # zdarzenia
    d.box(395, 590, 190, 50, "/pv_events", "kolejka zdarzeń", "ipc")
    d.arrow([(490, 556), (490, 590)], "mq", "mq_send", at=(498, 578), anchor="start")
    d.box(645, 587, 175, 56, "P7 alarm", "OK / WARN / CRIT", "proc")
    d.arrow([(585, 615), (645, 615)], "mq")

    # operator i nadzorca
    d.box(40, 690, 140, 52, "pvctl", "operator", "ext")
    d.box(235, 690, 150, 52, "/pv_cmd", "polecenia", "ipc")
    d.box(440, 690, 160, 52, "P8 admin", "login, status, restart", "proc")
    d.box(690, 684, 260, 64, "nadzorca pvfarm", "fork() · waitpid() · restart\nsprzątanie obiektów IPC", "sup")
    d.arrow([(180, 716), (235, 716)], "mq")
    d.arrow([(385, 716), (440, 716)], "mq")
    d.arrow([(600, 716), (690, 716)], "sig", "kill(SIGTERM)", at=(645, 708), dashed=True)
    d.box(235, 784, 150, 46, "/pv_reply_<pid>", "odpowiedź", "ipc")
    d.arrow([(520, 742), (520, 807), (385, 807)], "mq")
    d.arrow([(235, 807), (110, 807), (110, 742)], "mq")
    d.arrow([(905, 684), (905, 556)], "def", "fork()", at=(913, 624), anchor="start", dashed=True)

    legend(d, 872, [("box", "proc", "proces systemu"), ("box", "sup", "nadzorca / semafor stanu"),
                    ("box", "ipc", "obiekt IPC"), ("box", "ext", "program zewnętrzny"),
                    ("edge", "data", "dane"), ("edge", "mq", "kolejka"), ("edge", "sem", "semafor"),
                    ("edge", "sig", "sygnał", True)])
    d.save()


# =====================================================================================
# 01 - fork / waitpid / restart
# =====================================================================================
def procesy():
    d = Diagram("fork_waitpid", 960, 420, "Cykl życia procesu: fork, zombie, waitpid, restart")
    d.box(40, 40, 190, 56, "start_process(id)", "supervisor.c", "sup")
    d.box(290, 40, 120, 56, "fork()", "", "sup")
    d.box(480, 10, 240, 56, "dziecko (pid == 0)", "FUNCS[id]() – while (!stop_flag)", "proc")
    d.box(480, 90, 240, 56, "rodzic (pid > 0)", "proc[id]: pid, RUNNING", "sup")
    d.box(780, 10, 160, 56, "koniec procesu", "exit(0) albo sygnał", "proc")
    d.box(780, 130, 160, 56, "zombie (Z)", "czeka na waitpid", "bad")
    d.box(700, 240, 240, 56, "waitpid(-1, &st, WNOHANG)", "nadzorca, co 1 s", "sup", mono=False)
    d.diamond(560, 268, 150, 70, "zamykanie?", "stop_flag")
    d.diamond(330, 268, 150, 70, "restarts < 5 ?")
    d.box(485, 350, 150, 44, "nie restartuj", "", "ext")
    d.box(255, 350, 150, 44, "PS_FAILED", "", "bad")

    d.arrow([(230, 68), (290, 68)])
    d.arrow([(410, 58), (445, 58), (445, 38), (480, 38)])
    d.arrow([(410, 78), (445, 78), (445, 118), (480, 118)])
    d.arrow([(720, 38), (780, 38)])
    d.arrow([(860, 66), (860, 130)])
    d.arrow([(860, 186), (860, 240)], "def", "odczyt kodu wyjścia", at=(852, 218), anchor="end")
    d.arrow([(700, 268), (635, 268)])
    d.arrow([(560, 303), (560, 350)], "def", "tak", at=(568, 330), anchor="start")
    d.arrow([(485, 268), (405, 268)], "def", "nie", at=(445, 260))
    d.arrow([(330, 303), (330, 350)], "bad", "nie", at=(338, 330), anchor="start")
    d.arrow([(255, 268), (135, 268), (135, 96)], "ok", "tak: restarts++\nponowny fork()",
            at=(145, 170), anchor="start")
    d.save()


# =====================================================================================
# 02 - pamięć dzielona
# =====================================================================================
def pamiec():
    d = Diagram("pamiec_dzielona", 920, 420, "Pamięć dzielona POSIX zmapowana do kilku procesów")
    steps = [("shm_open", "utwórz obiekt"), ("ftruncate", "ustaw rozmiar"), ("mmap", "podłącz"),
             ("shm->pole", "zwykły dostęp"), ("shm_unlink", "usuń na końcu")]
    for i, (t, s) in enumerate(steps):
        d.box(20 + 180 * i, 20, 160, 46, t, s, "sup", mono=True)
        if i:
            d.arrow([(180 * i, 43), (20 + 180 * i, 43)])
    d.text(460, 98, "każdy proces ma własną przestrzeń adresową…")
    names = [("nadzorca", "tworzy (ipc_create)"), ("P1 sensors", "dziedziczy po fork()"),
             ("P3 inverter", "dziedziczy po fork()"), ("pvsim", "dołącza (ipc_attach)")]
    for i, (n, how) in enumerate(names):
        x = 40 + 220 * i
        d.rect(x, 110, 180, 170, "band", 10)
        d.text(x + 90, 132, n, "t")
        d.text(x + 90, 148, how)
        d.box(x + 15, 158, 150, 28, "kod programu", "", "state")
        d.box(x + 15, 192, 150, 28, "stos, zmienne", "", "state")
        d.box(x + 15, 228, 150, 40, "pv_shm_t *shm", "", "ipc", mono=True)
    for i, tx in enumerate((250, 400, 520, 670)):
        d.arrow([(130 + 220 * i, 268), (tx, 340)], "data")
    d.text(460, 318, "…ale obszar MAP_SHARED to ta sama pamięć", "lbl")
    d.box(170, 340, 580, 56, "obiekt jądra /dev/shm/pv_shm",
          "sizeof(pv_shm_t) bajtów – zapis jednego procesu od razu widzą inne", "net")
    d.save()


# =====================================================================================
# 03 - semafory powiadamiające
# =====================================================================================
def semafory():
    d = Diagram("semafory_notify", 880, 290, "P1 budzi sterowniki semaforami notify")
    d.box(30, 117, 170, 56, "P1 sensors", "nowe dane w /pv_shm", "proc")
    procs = [("P_GRID", "P2 grid"), ("P_INVERTER", "P3 inverter"),
             ("P_TRACKER", "P4 tracker"), ("P_THERMAL", "P5 thermal")]
    d.line([(200, 145), (265, 145)], "sem")
    d.line([(265, 42), (265, 246)], "sem")
    d.text(232, 137, "sem_post", "lbl")
    for i, (sem, p) in enumerate(procs):
        y = 20 + 68 * i
        d.arrow([(265, y + 22), (330, y + 22)], "sem")
        d.box(330, y, 210, 44, f"notify[{sem}]", "", "ipc", mono=True)
        d.arrow([(540, y + 22), (660, y + 22)], "sem", "sem_wait", at=(600, y + 15))
        d.box(660, y, 190, 44, p, "śpi → budzi się", "proc")
    d.save()


# =====================================================================================
# 04 - data race
# =====================================================================================
def data_race():
    d = Diagram("data_race", 960, 470, "Data race: licznik++ bez semafora i z semaforem")
    d.rect(15, 15, 455, 440, "band", 12)
    d.rect(490, 15, 455, 440, "band", 12)
    d.text(242, 42, "bez synchronizacji (unsafe)", "h1", color="bad")
    d.text(717, 42, "z semaforem (safe)", "h1", color="ok")
    for x, t in ((45, "czas"), (165, "proces A"), (305, "proces B"), (420, "licznik")):
        d.text(x, 74, t, "t")
    for x, t in ((640, "proces A"), (790, "proces B"), (905, "licznik")):
        d.text(x, 74, t, "t")

    left = [("A", "odczyt → 5", "5"), ("B", "odczyt → 5", "5"),
            ("A", "zapis 5+1 = 6", "6"), ("B", "zapis 5+1 = 6", "6")]
    for i, (who, s, val) in enumerate(left):
        y = 95 + 55 * i
        cx = 165 if who == "A" else 305
        d.text(45, y + 21, f"t{i + 1}")
        d.box(cx - 62, y, 124, 32, s, "", "proc" if who == "A" else "net")
        d.text(420, y + 21, val, "t m", color="bad" if i == 3 else None)
    d.box(40, 365, 410, 60, "wynik: 6 zamiast 7", "B nadpisał zapis A – zgubiona aktualizacja", "bad")

    right = [("A", "sem_wait → wchodzi", "5"), ("A", "odczyt → 5", None), ("A", "zapis 6", "6"),
             ("A", "sem_post", None), ("B", "odczyt → 6", None), ("B", "zapis 7", "7"),
             ("B", "sem_post", None)]
    for i, (who, s, val) in enumerate(right):
        y = 92 + 38 * i
        cx = 640 if who == "A" else 790
        d.box(cx - 68, y, 136, 28, s, "", "proc" if who == "A" else "net")
        if val:
            d.text(905, y + 19, val, "t m", color="ok" if val == "7" else None)
    d.box(722, 130, 136, 28, "sem_wait → śpi", "", "ext")
    d.line([(790, 158), (790, 206)], "def", dashed=True)
    d.box(722, 206, 136, 28, "budzi się", "", "net")
    d.line([(568, 92), (562, 92), (562, 234), (568, 234)], "ok")
    d.line([(862, 206), (868, 206), (868, 320), (862, 320)], "ok")
    d.box(505, 365, 425, 60, "wynik: 7 – poprawnie", "sekcje krytyczne wykonują się po kolei", "ok")
    d.save()


# =====================================================================================
# 05 - producent-konsument
# =====================================================================================
def producent_konsument():
    d = Diagram("bufor_cykliczny", 980, 310, "Bufor cykliczny producent–konsument z trzema semaforami")
    d.box(300, 14, 170, 46, "empty = 11", "wolne miejsca", "ipc", mono=True)
    d.box(500, 14, 170, 46, "full = 5", "elementy w buforze", "ipc", mono=True)
    d.box(700, 14, 150, 46, "mutex = 1", "bufor wolny", "ipc", mono=True)
    x0, cw = 240, 34
    for i in range(16):
        d.rect(x0 + cw * i, 110, cw, 46, "cellf" if 3 <= i <= 7 else "state", 3)
        d.text(x0 + cw * i + cw / 2, 102, str(i))
    for i, (pos, a, b) in enumerate(((3, "out", "stąd czyta P1"), (8, "in", "tu pisze producent"))):
        cx = x0 + cw * pos + cw / 2
        d.arrow([(cx, 188), (cx, 160)], "data")
        d.text(cx, 203, a, "t m")
        d.text(cx, 219, b)
    d.line([(x0 + cw * 15 + cw / 2, 156), (x0 + cw * 15 + cw / 2, 260), (x0 + cw / 2, 260)], "def")
    d.arrow([(x0 + cw / 2, 260), (x0 + cw / 2, 160)], "def")
    d.text(512, 280, "in = (in + 1) % 16 – po ostatnim miejscu indeks wraca na początek", "lbl")

    d.box(30, 70, 150, 46, "pvsim", "producent", "ext")
    d.box(30, 140, 150, 46, "P9 netgw", "producent", "proc")
    d.line([(180, 93), (210, 93), (210, 128)], "data")
    d.line([(180, 163), (210, 163), (210, 138)], "data")
    d.arrow([(210, 133), (240, 133)], "data")
    d.text(210, 60, "ring_put_timed()", "lbl")
    d.text(210, 204, "ring_put()", "lbl")
    d.box(830, 108, 130, 50, "P1 sensors", "konsument", "proc")
    d.arrow([(784, 133), (830, 133)], "data")
    d.text(830, 178, "ring_get()", "lbl", "start")
    d.save()


# =====================================================================================
# 06 - kolejki komunikatów
# =====================================================================================
def kolejka_zdarzen():
    d = Diagram("kolejka_zdarzen", 900, 250, "Kolejka zdarzeń /pv_events z priorytetami")
    for i, p in enumerate(["P2 grid", "P3 inverter", "P4 tracker", "P5 thermal"]):
        y = 20 + 48 * i
        d.box(30, y, 150, 38, p, "", "proc")
        d.line([(180, y + 19), (230, y + 19)], "mq")
    d.text(105, 222, "… oraz P1, P6, P8")
    d.line([(230, 39), (230, 183)], "mq")
    d.arrow([(230, 111), (300, 111)], "mq")
    d.rect(300, 30, 320, 165, "ipc", 10)
    d.text(460, 54, "/pv_events", "t m")
    d.text(460, 70, "maks. 10 wiadomości · nadawcy z O_NONBLOCK")
    for i, (k, s) in enumerate([("m2", "prio 2 · CRIT · sieć poza normą"),
                                ("m1", "prio 1 · WARN · wiatr → STOW"),
                                ("state", "prio 0 · INFO · falownik MPPT")]):
        d.rect(318, 84 + 34 * i, 284, 26, k, 5)
        d.text(460, 102 + 34 * i, s, "t sm")
    d.arrow([(620, 111), (700, 111)], "mq")
    d.text(660, 131, "najpierw", "lbl")
    d.text(660, 146, "prio 2", "lbl")
    d.box(700, 83, 175, 56, "P7 alarm", "mq_timedreceive (0,5 s)", "proc")
    d.text(460, 222, "mq_send(q, &ev, sizeof ev, level) – priorytet = poziom alarmu", "s m")
    d.save()


def kolejka_polecen():
    d = Diagram("kolejka_polecen", 880, 290, "Polecenia operatora: /pv_cmd i kolejki odpowiedzi")
    d.box(40, 60, 170, 56, "pvctl", "operator, pid 1234", "ext")
    d.box(40, 170, 170, 56, "pvctl", "drugi operator, pid 1250", "ext")
    d.box(340, 20, 180, 44, "/pv_reply_1234", "", "ipc", mono=True)
    d.box(340, 118, 180, 50, "/pv_cmd", "wspólna dla wszystkich", "ipc")
    d.box(340, 222, 180, 44, "/pv_reply_1250", "", "ipc", mono=True)
    d.box(660, 115, 190, 56, "P8 admin", "mq_receive → handle()", "proc")
    d.arrow([(210, 100), (280, 100), (280, 135), (340, 135)], "mq")
    d.arrow([(210, 185), (280, 185), (280, 151), (340, 151)], "mq")
    d.text(214, 92, "{client, \"status\"}", "lbl", "start")
    d.arrow([(520, 143), (660, 143)], "mq")
    d.arrow([(755, 115), (755, 42), (520, 42)], "mq", "{ok, tekst}", at=(640, 34))
    d.arrow([(340, 42), (125, 42), (125, 60)], "mq")
    d.arrow([(755, 171), (755, 244), (520, 244)], "mq", "{ok, tekst}", at=(640, 262))
    d.arrow([(340, 244), (125, 244), (125, 226)], "mq")
    d.save()


# =====================================================================================
# 07 - sygnały: ścieżka shutdown
# =====================================================================================
def sygnaly():
    d = Diagram("shutdown", 940, 530, "Sygnały: ścieżka polecenia shutdown")
    lanes = [(100, "pvctl", "ext"), (320, "P8 admin", "proc"), (560, "nadzorca", "sup"),
             (820, "dzieci P1–P7", "proc")]
    for x, n, k in lanes:
        d.box(x - 80, 16, 160, 44, n, "", k)
        d.parts.append(f'<line class="life" x1="{x}" y1="60" x2="{x}" y2="515"/>')

    def note(cx, y, w, lines, kind="state"):
        h = 12 + 16 * len(lines)
        d.rect(cx - w / 2, y, w, h, kind, 6)
        for i, s in enumerate(lines):
            d.text(cx, y + 21 + 16 * i, s)

    d.arrow([(100, 100), (320, 100)], "mq", "shutdown (kolejka /pv_cmd)")
    d.arrow([(320, 150), (560, 150)], "sig", "kill(nadzorca, SIGTERM)", dashed=True)
    note(560, 172, 250, ["handler: stop_flag = 1", "sleep(1) przerwany (EINTR)",
                         "koniec pętli → mode = SHUTDOWN"], "sup")
    d.arrow([(560, 270), (820, 270)], "sig", "kill(pid, SIGTERM) × 8", dashed=True)
    note(820, 292, 230, ["stop_flag = 1", "sem_wait / mq_receive → EINTR",
                         "stan bezpieczny: GCB=0, OFF, STOW", "P6: zapis energii, exit(0)"], "proc")
    d.arrow([(820, 410), (560, 410)], "def", "zakończenie dzieci")
    note(560, 432, 330, ["while (wait(NULL) > 0);  – czekaj na wszystkie",
                         "ipc_destroy(): shm_unlink, sem_unlink, mq_unlink"], "sup")
    d.save()


# =====================================================================================
# 08 - zakleszczenie
# =====================================================================================
def zakleszczenie():
    d = Diagram("zakleszczenie", 940, 340, "Zakleszczenie: zła i dobra kolejność semaforów")
    d.rect(10, 10, 450, 320, "band", 12)
    d.rect(480, 10, 450, 320, "band", 12)
    d.text(235, 38, "Błędnie: najpierw mutex, potem empty", "h1", color="bad")
    d.text(705, 38, "Poprawnie (ring.c): empty, potem mutex", "h1", color="ok")

    d.box(40, 70, 150, 50, "Producent", "trzyma mutex", "proc")
    d.box(280, 70, 150, 50, "mutex = 0", "zajęty", "ipc", mono=True)
    d.box(280, 220, 150, 50, "Konsument", "czeka na mutex", "proc")
    d.box(40, 220, 150, 50, "empty = 0", "bufor pełny", "ipc", mono=True)
    d.arrow([(280, 95), (190, 95)], "bad", "trzyma")
    d.arrow([(115, 120), (115, 220)], "bad", "czeka", at=(107, 174), anchor="end")
    d.arrow([(190, 245), (280, 245)], "bad", dashed=True)
    d.text(235, 290, "miejsce zwolni tylko konsument", "lbl")
    d.arrow([(355, 220), (355, 120)], "bad", "czeka", at=(363, 174), anchor="start")
    d.text(235, 316, "cykl oczekiwania → nikt nie ruszy", "t", color="bad")

    d.box(510, 70, 150, 50, "Producent", "nic nie trzyma", "proc")
    d.box(750, 70, 150, 50, "mutex = 1", "wolny", "ipc", mono=True)
    d.box(750, 220, 150, 50, "Konsument", "bierze element", "proc")
    d.box(510, 220, 150, 50, "empty = 0", "bufor pełny", "ipc", mono=True)
    d.arrow([(600, 120), (600, 220)], "def", "czeka", at=(608, 174), anchor="start")
    d.arrow([(825, 220), (825, 120)], "def", "na chwilę", at=(833, 174), anchor="start", both=True)
    d.arrow([(750, 245), (660, 245)], "ok")
    d.text(705, 290, "sem_post(empty) budzi producenta", "lbl")
    d.arrow([(560, 220), (560, 120)], "ok", "budzi", at=(552, 174), anchor="end", dashed=True)
    d.text(705, 316, "brak cyklu – złamane „trzymanie i oczekiwanie”", "t", color="ok")
    d.save()


# =====================================================================================
# 09 - UDP
# =====================================================================================
def udp():
    d = Diagram("udp", 920, 500, "Gniazda UDP i budowa pakietu czujnika")
    d.text(165, 30, "pvsim -u (nadawca)", "h1")
    d.text(755, 30, "P9 netgw (odbiorca)", "h1")
    left = ["socket(AF_INET, SOCK_DGRAM)", "pkt.ts_us = teraz [µs]", "HMAC(…) → pkt.mac",
            "sendto(host:5555)"]
    right = ["socket(AF_INET, SOCK_DGRAM)", "bind(0.0.0.0:5555)", "last_ts = 0",
             "recvfrom() – czeka", "sprawdź HMAC", "sprawdź ts_us → ring_put()"]
    for col, items, kind in ((40, left, "ext"), (630, right, "proc")):
        for i, s in enumerate(items):
            d.box(col, 45 + 55 * i, 250, 38, s, "", kind, mono=True)
            if i:
                d.arrow([(col + 125, 45 + 55 * i - 17), (col + 125, 45 + 55 * i)])
    d.arrow([(290, 229), (630, 229)], "net", "datagram UDP, 45 B")
    d.text(460, 249, "bez połączenia i bez potwierdzeń")

    d.text(40, 400, "udp_packet_t – __attribute__((packed)), bez dziur między polami", "t", "start")
    d.box(40, 412, 100, 46, "sensor", "uint8_t", "state", mono=True)
    d.box(140, 412, 200, 46, "ts_us", "uint64_t, htobe64", "state", mono=True)
    d.box(340, 412, 160, 46, "value", "uint32_t, htonl", "state", mono=True)
    d.box(500, 412, 380, 46, "mac", "uint8_t[32] – HMAC z sensor, ts_us, value", "ipc", mono=True)
    for x, s, a in ((40, "0", "start"), (140, "1", "middle"), (340, "9", "middle"),
                    (500, "13", "middle"), (880, "45 B", "end")):
        d.text(x, 476, s, "s m", a)
    d.save()


# =====================================================================================
# 10 - kryptografia
# =====================================================================================
def hmac():
    d = Diagram("hmac", 1000, 480, "Podpis HMAC-SHA256 i ochrona przed powtórzeniem")
    d.rect(10, 18, 980, 92, "band", 12)
    d.rect(10, 212, 980, 256, "band", 12)
    d.text(24, 40, "nadawca · pvsim -u", "t", "start")
    d.text(24, 234, "odbiorca · P9 netgw", "t", "start")
    d.box(210, 46, 210, 52, "sensor, ts_us, value", "dane (13 B)", "state", mono=True)
    d.box(470, 46, 200, 52, "HMAC-SHA256", "OpenSSL", "sup")
    d.box(720, 46, 210, 52, "pakiet 45 B", "dane | mac (32 B)", "ipc")
    d.arrow([(420, 72), (470, 72)])
    d.arrow([(670, 72), (720, 72)], "def", "mac", at=(695, 64))
    d.box(470, 130, 200, 50, "klucz 32 B", "pvfarm.key – ta sama kopia", "net")
    d.arrow([(570, 130), (570, 98)], "net")
    d.arrow([(570, 180), (570, 240)], "net")
    d.arrow([(825, 98), (825, 240)], "net", "sendto → sieć UDP\n(ktoś może zmienić bajty\nalbo nagrać i powtórzyć)",
            at=(835, 152), anchor="start")

    d.box(720, 240, 210, 52, "odebrany pakiet", "recvfrom()", "ipc")
    d.box(470, 240, 200, 52, "HMAC-SHA256", "z odebranych danych", "sup")
    d.box(230, 240, 190, 52, "CRYPTO_memcmp", "mac' == pkt.mac ?", "sup", mono=True)
    d.arrow([(720, 266), (670, 266)], "def", "dane", at=(695, 258))
    d.arrow([(470, 266), (420, 266)], "def", "mac'", at=(445, 258))
    d.arrow([(825, 292), (825, 320), (400, 320), (400, 292)], "def", "pkt.mac", at=(612, 314))
    d.box(230, 340, 190, 52, "świeży ts_us?", "> last_ts i wiek ≤ 2 s", "sup")
    d.arrow([(325, 292), (325, 340)], "ok", "równe", at=(317, 322), anchor="end")
    d.box(230, 416, 190, 40, "ring_put → P1", "", "ok")
    d.arrow([(325, 392), (325, 416)], "ok", "tak", at=(317, 408), anchor="end")
    d.box(20, 300, 170, 50, "odrzuć pakiet", "log tylko 3 pierwszych", "bad")
    d.arrow([(230, 266), (105, 266), (105, 300)], "bad", "różne", at=(168, 258))
    d.arrow([(230, 366), (105, 366), (105, 350)], "bad", "nie", at=(168, 384))
    d.text(450, 370, "powtórzony pakiet ma ten sam ts_us → odrzucony;", "s", "start")
    d.text(450, 388, "zmiana ts_us bez klucza psuje podpis HMAC", "s", "start")
    d.save()


def haslo():
    d = Diagram("haslo", 900, 270, "Hasło administratora: openssl passwd -6 i crypt()")
    d.text(24, 30, "make setup – tworzenie konta", "t", "start")
    d.text(24, 166, "logowanie – sprawdzanie hasła", "t", "start")
    d.box(30, 42, 150, 50, "hasło", "tajne_haslo", "state")
    d.box(240, 42, 200, 50, "openssl passwd -6", "losowa sól, SHA-512", "sup", mono=True)
    d.box(500, 42, 370, 50, "admin:$6$sól$hash", "plik pvfarm.cred (nie ma w git)", "ipc", mono=True)
    d.arrow([(180, 67), (240, 67)])
    d.arrow([(440, 67), (500, 67)])
    d.box(30, 180, 150, 50, "pvctl", "getpass() – bez echa", "ext")
    d.box(240, 180, 200, 50, "crypt(hasło, hash)", "P8 admin, libcrypt", "proc", mono=True)
    d.box(500, 180, 190, 50, "strcmp(wynik, hash)", "", "proc", mono=True)
    d.arrow([(180, 205), (240, 205)], "mq", "/pv_cmd", at=(210, 197))
    d.arrow([(600, 92), (600, 135), (340, 135), (340, 180)], "def",
            "zapisany hash: algorytm $6$ i sól", at=(470, 128))
    d.arrow([(440, 205), (500, 205)])
    d.box(750, 170, 120, 30, "zalogowany", "", "ok")
    d.box(750, 214, 120, 30, "błąd logowania", "", "bad")
    d.arrow([(690, 197), (720, 197), (720, 185), (750, 185)], "ok")
    d.arrow([(690, 213), (720, 213), (720, 229), (750, 229)], "bad")
    d.save()


# =====================================================================================
# 11 - algorytm sterowania
# =====================================================================================
def falownik():
    d = Diagram("falownik_automat", 920, 450, "Automat stanów falownika (P3)")
    d.box(380, 22, 160, 52, "FAULT", "awaria", "bad", r=26)
    d.box(40, 186, 170, 56, "STANDBY", "gotowy, bez mocy", "state", r=28)
    d.box(380, 186, 160, 56, "MPPT", "pełna moc", "ok", r=28)
    d.box(710, 186, 170, 56, "LIMITED", "moc = limit %", "ipc", r=28)
    d.box(380, 372, 160, 52, "OFF", "wyłączony", "ext", r=26)

    d.arrow([(210, 205), (380, 205)], "ok", "GCB=1, dzień, Vdc ≥ 150", at=(295, 197))
    d.arrow([(380, 228), (210, 228)], "def", "GCB=0 / noc / Vdc < 150", at=(295, 246))
    d.arrow([(540, 205), (710, 205)], "def", "limit < 100", at=(625, 197))
    d.arrow([(710, 228), (540, 228)], "def", "limit = 100", at=(625, 246))

    d.arrow([(460, 186), (460, 74)], "bad", "Vdc > 900 lub Idc > 14 A", at=(470, 136), anchor="start")
    d.arrow([(90, 186), (90, 40), (380, 40)], "bad")
    d.arrow([(795, 186), (795, 40), (540, 40)], "bad")
    d.arrow([(380, 62), (150, 62), (150, 186)], "ok", "ack i przyczyna ustąpiła", at=(265, 56))

    d.arrow([(460, 242), (460, 372)], "def", "serwis / shutdown\n/ Tinv > 80 °C", at=(470, 300), anchor="start")
    d.arrow([(125, 242), (125, 390), (380, 390)], "def")
    d.arrow([(795, 242), (795, 390), (540, 390)], "def")
    d.arrow([(380, 412), (100, 412), (100, 242)], "ok", "tryb RUN i Tinv ≤ 80 °C", at=(240, 432))
    d.save()


def histereza():
    d = Diagram("histereza", 720, 290, "Histereza wentylatora: włącz > 40 °C, wyłącz < 35 °C")

    def tx(t):
        return 80 + (t - 30) * 40

    d.rect(tx(35), 70, tx(40) - tx(35), 165, "band", 6)
    d.text((tx(35) + tx(40)) / 2, 62, "strefa histerezy – stan bez zmian")
    d.arrow([(80, 245), (690, 245)], "def")
    d.arrow([(80, 245), (80, 60)], "def")
    for t in (30, 35, 40, 45):
        d.line([(tx(t), 245), (tx(t), 251)])
        d.text(tx(t), 266, f"{t}")
    d.text(690, 284, "Tinv [°C]", "s", "end")
    d.text(70, 224, "wył.", "s", "end")
    d.text(70, 94, "wł.", "s", "end")
    d.text(70, 46, "wentylator", "s", "start")
    d.line([(80, 220), (tx(40), 220)], "sig")
    d.arrow([(130, 220), (170, 220)], "sig")
    d.arrow([(tx(40), 220), (tx(40), 90)], "sig")
    d.line([(tx(40), 90), (680, 90)], "sig")
    d.line([(680, 90), (tx(35), 90)], "sem")
    d.arrow([(650, 90), (610, 90)], "sem")
    d.arrow([(tx(35), 90), (tx(35), 220)], "sem")
    d.text(tx(40) + 10, 160, "grzanie: włącz", "lbl", "start", color=None)
    d.text(tx(40) + 10, 176, "gdy Tinv > 40", "lbl", "start")
    d.text(tx(35) - 10, 160, "chłodzenie: wyłącz", "lbl", "end")
    d.text(tx(35) - 10, 176, "gdy Tinv < 35", "lbl", "end")
    d.save()


ALL = [architektura, procesy, pamiec, semafory, data_race, producent_konsument,
       kolejka_zdarzen, kolejka_polecen, sygnaly, zakleszczenie, udp, hmac, haslo,
       falownik, histereza]


def main():
    for f in ALL:
        f()


if __name__ == "__main__":
    main()
