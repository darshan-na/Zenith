#!/usr/bin/env python3
"""Check a built site for broken internal links, images and #anchors.

    python3 tools/check_links.py <site-dir>

External (http/https/mailto) links are not fetched. Exits 1 if anything is broken.
"""
import os
import sys
from html.parser import HTMLParser
from urllib.parse import unquote, urlsplit


class Collector(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.ids = set()
        self.refs = []  # (attr, value, line)

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if a.get("id"):
            self.ids.add(a["id"])
        if tag == "a" and a.get("name"):
            self.ids.add(a["name"])
        for attr in ("href", "src"):
            if a.get(attr) and not (tag == "link" and a.get("rel") in ("canonical", "alternate")):
                self.refs.append((attr, a[attr], self.getpos()[0]))


def resolve(site, page, path):
    """Map a URL path to a file in the site, the way a static host would."""
    if not path:
        return page
    target = os.path.normpath(os.path.join(site, path.lstrip("/")) if path.startswith("/")
                              else os.path.join(os.path.dirname(page), path))
    if os.path.isdir(target):
        target = os.path.join(target, "index.html")
    return target


def main():
    if len(sys.argv) != 2:
        print(__doc__.strip())
        return 2
    site = os.path.abspath(sys.argv[1])
    pages = {}
    for root, _, files in os.walk(site):
        for name in files:
            if name.endswith(".html"):
                path = os.path.join(root, name)
                c = Collector()
                with open(path, encoding="utf-8") as f:
                    c.feed(f.read())
                pages[path] = c

    problems = []
    for page, c in sorted(pages.items()):
        rel_page = os.path.relpath(page, site)
        for attr, value, line in c.refs:
            url = urlsplit(value)
            if url.scheme or value.startswith("//") or value.startswith("data:"):
                continue
            target = resolve(site, page, unquote(url.path))
            if not os.path.exists(target):
                problems.append(f"{rel_page}:{line}: {attr}=\"{value}\" -> file not found")
                continue
            if url.fragment and target in pages and unquote(url.fragment) not in pages[target].ids:
                problems.append(f"{rel_page}:{line}: {attr}=\"{value}\" -> no element with id=\"{url.fragment}\"")

    for p in problems:
        print(p)
    if problems:
        print(f"\n{len(problems)} broken link(s) in {len(pages)} pages.")
        return 1
    print(f"Links OK ({len(pages)} pages checked).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
