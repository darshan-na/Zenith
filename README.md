# Zenith

A C++ static site generator for a personal site: markdown in, a fast, minimal, readable website out.

## Prerequisites
- C++20 compatible compiler
- CMake 3.10+
- cmark-gfm (Markdown parser)
- tinyxml2 (RSS generation)
- yaml-cpp (config)
- Python 3 (only for the preview server and link checker in `tools/`)

On macOS: `brew install cmake cmark-gfm tinyxml2 yaml-cpp`.
On Ubuntu: `sudo apt install libcmark-gfm-dev libcmark-gfm-extensions-dev libtinyxml2-dev libyaml-cpp-dev`.

## Build

```bash
cmake -S . -B build
cmake --build build
./build/zenith            # run from this folder; reads config.yaml
```

```
zenith [--config FILE] [--content DIR] [--output DIR] [--drafts]

  --config FILE   config file to read (default: config.yaml)
  --content DIR   read content (and DIR/images) from here instead of the configured folders
  --output DIR    write the site here instead of the configured output folder
  --drafts        include posts/projects marked `draft: true` (for local preview)
```

Content is read and checked before the output folder is replaced, so a typo in a post can't wipe the site.
Builds are reproducible: rebuilding unchanged content produces byte-identical files.

## Tools

```bash
python3 tools/serve.py --open           # preview with drafts, rebuild on save, live reload
python3 tools/check_links.py <site-dir> # fail on broken internal links / #anchors / images
```

The content repo's `./site` script wraps both; see its README.

## Configuration (`config.yaml`)

| key | default | |
| --- | --- | --- |
| `content` | `content` | folder with `aboutme.md`, `blogs/`, `projects/` |
| `output` | `public` | where the site is written |
| `template` | `src/templates` | HTML templates |
| `assets` | `assets` | css, js, fonts |
| `images` | `<content>/images` | copied to `/images` |
| `site_url` | `https://darshanna.com` | used for canonical URLs, RSS and the sitemap |
| `site_name` | `Darshan N A` | header, `<title>`, RSS |
| `author` | site name | footer, meta |
| `site_description` | (a sentence) | default meta description |
| `blog_intro` | (a sentence) | under the Blog heading, and the RSS description |
| `home_posts` | `5` | posts listed on the home page |

## What it generates

- `/` the about page (`aboutme.md`) followed by the latest posts
- `/blogs/` posts grouped by year with a topics row; `/blogs/<slug>.html` each post with date, reading time,
  tags and older/newer links; `/blogs/tag/<tag>.html` per tag
- `/projects/` and `/projects/<slug>.html`
- `/rss.xml`, `/sitemap.xml`, `/robots.txt`, `/404.html`

Markdown is GitHub-flavoured (tables, strikethrough, autolinks, task lists, footnotes) plus GitHub-style
callouts (`> [!NOTE]`, `[!TIP]`, `[!IMPORTANT]`, `[!WARNING]`, `[!CAUTION]`). Headings get ids and a hover
permalink; tables are wrapped so they scroll on small screens; images are lazy-loaded.

## Theme

`assets/css/styles.css`: one reading column, a serif for prose (Source Serif 4, self-hosted, OFL) and the
[Flexoki](https://stephango.com/flexoki) palette, light and dark. Every text colour, including each syntax
colour on the code background, meets WCAG AA contrast. The theme follows the OS setting until the reader
picks one. Code highlighting is highlight.js (self-hosted in `assets/js/highlight.min.js`) and applies only
to fenced blocks that name a language.
