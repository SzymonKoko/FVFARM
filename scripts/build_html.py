"""
Generuje wersję HTML materiałów do nauki: nauka/*.md -> nauka/html/*.html

Używa gotowych bibliotek: Python-Markdown (konwersja) i Pygments (kolorowanie kodu C).
Uruchomienie (bez instalowania niczego na stałe):

    uv run --with markdown --with pygments scripts/build_html.py

Najpierw generuje schematy (build_diagrams.py -> nauka/diagrams/*.svg) i kopiuje je
do nauka/html/diagrams/. Obrazek z Markdowna staje się <figure> z podpisem z tekstu alt.

Linki do kodu (../src/plik.c#L27) zamieniane są na linki do GitHuba, przypięte do
bieżącego commita - otwierają się dokładnie na tej linii, którą opisuje tekst.
"""
import html
import pathlib
import re
import shutil
import subprocess

import markdown
from pygments.formatters import HtmlFormatter

import build_diagrams

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "nauka"
OUT = SRC / "html"
REPO = "https://github.com/SzymonKoko/FVFARM/blob"

COMMIT = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT,
                        capture_output=True, text=True, check=True).stdout.strip()


def out_name(md_file: pathlib.Path) -> str:
    return "index.html" if md_file.stem == "README" else md_file.stem + ".html"


def page_title(text: str) -> str:
    first = text.splitlines()[0].lstrip("# ").strip()
    return first


def fix_links(text: str) -> str:
    # ../src/plik.c#L27  ->  GitHub, ten sam commit, ta sama linia
    text = re.sub(r"\]\(\.\./([^)#\s]+)(#L\d+)?\)",
                  lambda m: f"]({REPO}/{COMMIT}/{m[1]}{m[2] or ''})", text)
    # 03_semafory.md -> 03_semafory.html, README.md -> index.html
    text = re.sub(r"\]\(([0-9]{2}_[a-z_]+|README)\.md\)",
                  lambda m: "](index.html)" if m[1] == "README" else f"]({m[1]}.html)", text)
    text = re.sub(r"\[([0-9]{2}_[a-z_]+)\.md\]", r"[\1.html]", text)   # tekst linku też
    return text


def render(text: str) -> str:
    body = markdown.markdown(
        fix_links(text),
        extensions=["tables", "fenced_code", "codehilite", "toc", "sane_lists"],
        extension_configs={"codehilite": {"guess_lang": False, "css_class": "code"}},
    )
    # tabele w przewijanym pojemniku (wąskie ekrany), linki do GitHuba w nowej karcie
    body = body.replace("<table>", '<div class="table-wrap"><table>').replace("</table>", "</table></div>")
    # schemat: <p><img alt="opis" src="..."></p>  ->  <figure> z podpisem
    body = re.sub(r'<p><img alt="([^"]*)" src="([^"]+)" ?/?></p>',
                  r'<figure><a href="\2" target="_blank" title="Otwórz w pełnym rozmiarze">'
                  r'<img src="\2" alt="\1" loading="lazy"></a><figcaption>\1</figcaption></figure>', body)
    body = body.replace('<a href="https://', '<a target="_blank" rel="noopener" href="https://')
    return body


PAGE = """<!DOCTYPE html>
<html lang="pl">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title} – Farma PV, nauka</title>
<link rel="stylesheet" href="style.css">
</head>
<body>
<header class="topbar">
  <a class="brand" href="index.html">Farma PV · materiały do obrony</a>
  <label class="menu-btn" for="menu">Spis tematów</label>
</header>
<input type="checkbox" id="menu" hidden>
<div class="layout">
  <nav class="sidebar">
    <ol>
{nav}
    </ol>
    <p class="commit">Kod: commit <a target="_blank" rel="noopener" href="https://github.com/SzymonKoko/FVFARM/tree/{commit}">{short}</a></p>
  </nav>
  <main>
    <article>
{body}
    </article>
    <footer class="pager">{prev}{next}</footer>
  </main>
</div>
</body>
</html>
"""


def build():
    OUT.mkdir(exist_ok=True)
    build_diagrams.main()
    shutil.rmtree(OUT / "diagrams", ignore_errors=True)
    shutil.copytree(SRC / "diagrams", OUT / "diagrams")
    files = sorted(SRC.glob("*.md"), key=lambda p: (p.stem != "README", p.stem))
    pages = [(f, out_name(f), page_title(f.read_text(encoding="utf-8"))) for f in files]

    for i, (f, name, title) in enumerate(pages):
        items = []
        for _, n, t in pages:
            current = ' aria-current="page"' if n == name else ""
            label = "Spis treści" if n == "index.html" else t
            items.append(f'      <li><a href="{n}"{current}>{html.escape(label)}</a></li>')
        nav = "\n".join(items)
        prev = (f'<a class="prev" href="{pages[i-1][1]}">← {html.escape(pages[i-1][2])}</a>'
                if i > 0 else "<span></span>")
        nxt = (f'<a class="next" href="{pages[i+1][1]}">{html.escape(pages[i+1][2])} →</a>'
               if i + 1 < len(pages) else "")
        doc = PAGE.format(title=html.escape(title), nav=nav, body=render(f.read_text(encoding="utf-8")),
                          prev=prev, next=nxt, commit=COMMIT, short=COMMIT[:7])
        (OUT / name).write_text(doc, encoding="utf-8")
        print(f"  {f.name:28} -> html/{name}")

    light = HtmlFormatter(style="friendly").get_style_defs(".code")
    dark = HtmlFormatter(style="github-dark").get_style_defs(".code")
    css = (SRC / "html_style.css").read_text(encoding="utf-8")
    css += "\n/* ---- kolorowanie kodu (Pygments) ---- */\n" + light
    css += "\n@media (prefers-color-scheme: dark) {\n" + dark + "\n}\n"
    (OUT / "style.css").write_text(css, encoding="utf-8")
    print(f"gotowe: {len(pages)} stron w {OUT}")


if __name__ == "__main__":
    build()
