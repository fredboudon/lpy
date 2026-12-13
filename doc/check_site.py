"""Verify the rendered HTML site against a matching installed L-Py package."""

import argparse
from pathlib import Path
from urllib.parse import unquote, urlsplit

from bs4 import BeautifulSoup


def check_site(root):
    import openalea.lpy as lpy

    pages = {
        file: BeautifulSoup(file.read_bytes(), "html.parser")
        for file in root.rglob("*.html") if "_static" not in file.parts
    }
    errors = set()
    symbols = set()
    downloads = set()
    for part in ("user", "developer", "extension", "api"):
        if root / part / "index.html" not in pages:
            errors.add(f"Missing section {part}")

    for file, page in pages.items():
        for element in page.select("[href], [src], object[data]"):
            link = element.get("href") or element.get("src") or element.get("data")
            if not link:
                continue
            url = urlsplit(link)
            if url.scheme or url.netloc:
                continue
            target = (file.parent / unquote(url.path)).resolve() if url.path else file
            if target.is_dir():
                target /= "index.html"
            if "_downloads" in target.parts:
                downloads.add(target)
            if not target.is_file():
                errors.add(f"{file.relative_to(root)} missing {link}")
            elif target in pages and url.fragment:
                if not pages[target].find(id=unquote(url.fragment)):
                    errors.add(f"{file.relative_to(root)} missing anchor {link}")

        if root / "api" / "python" in file.parents:
            for element in page.select('dt.sig[id^="openalea.lpy."]'):
                name = element["id"]
                obj = lpy
                try:
                    for part in name.split(".")[2:]:
                        obj = getattr(obj, part)
                except AttributeError:
                    errors.add(f"Missing Python export {name}")
                else:
                    symbols.add(name)

    if not symbols or not downloads:
        errors.add("Expected indexed Python objects and downloadable examples")
    print(f"{len(pages)} pages, {len(downloads)} downloads, {len(symbols)} Python exports")
    if errors:
        raise SystemExit("\n".join(sorted(errors)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("html", type=Path)
    check_site(parser.parse_args().html.resolve())
