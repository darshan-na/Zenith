#!/usr/bin/env python3
"""Local preview server for Zenith with rebuild-on-save and live reload.

    python3 tools/serve.py [--port 8000] [--config config.yaml] [--content DIR] [--no-drafts] [--open]

Watches the content folder, templates, assets and the engine sources. When something
changes it rebuilds (recompiling zenith first if C++ sources changed) and every open
browser tab reloads in place, keeping its scroll position. Build errors show up as a
banner at the bottom of the page. Drafts are included unless --no-drafts is given.

The preview is built into a temporary folder; the production output is never touched.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import webbrowser
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

RELOAD_SNIPPET = b"""<script>
(function () {
  var key = '__zenith_scroll:' + location.pathname, saved = sessionStorage.getItem(key);
  if (saved !== null) { sessionStorage.removeItem(key); window.scrollTo(0, +saved); }
  var seen = null;
  function banner(text) {
    var b = document.getElementById('__zenith_error');
    if (!text) { if (b) b.remove(); return; }
    if (!b) {
      b = document.createElement('pre'); b.id = '__zenith_error';
      b.style.cssText = 'position:fixed;left:0;right:0;bottom:0;z-index:9999;margin:0;padding:12px 16px;max-height:40vh;overflow:auto;background:#AF3029;color:#fff;font:12px/1.5 ui-monospace,monospace;white-space:pre-wrap';
      document.body.appendChild(b);
    }
    b.textContent = text;
  }
  function poll() {
    fetch('/__zenith', { cache: 'no-store' }).then(function (r) { return r.json(); }).then(function (s) {
      if (seen !== null && s.build !== seen) {
        sessionStorage.setItem(key, String(window.scrollY)); location.reload(); return;
      }
      seen = s.build; banner(s.error);
    }).catch(function () {}).then(function () { setTimeout(poll, 600); });
  }
  poll();
})();
</script>
"""


def read_config(path):
    """Tiny reader for the flat key: "value" config.yaml (avoids a PyYAML dependency)."""
    config = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            m = re.match(r'^\s*([A-Za-z0-9_]+)\s*:\s*(.*?)\s*$', line)
            if not m:
                continue
            value = re.sub(r'\s+#.*$', '', m.group(2))
            config[m.group(1)] = value.strip().strip('"').strip("'")
    return config


def snapshot(paths):
    state = {}
    for base in paths:
        if os.path.isfile(base):
            state[base] = os.stat(base).st_mtime_ns
            continue
        for root, dirs, files in os.walk(base):
            dirs[:] = [d for d in dirs if not d.startswith('.')]
            for name in files:
                if name.startswith('.') or name.endswith(('~', '.swp')):
                    continue
                p = os.path.join(root, name)
                try:
                    state[p] = os.stat(p).st_mtime_ns
                except FileNotFoundError:
                    pass
    return state


class State:
    def __init__(self):
        self.lock = threading.Lock()
        self.build = 0
        self.error = ""
        self.site_dir = None


STATE = State()


def run_build(args, out_dirs, engine_changed):
    if engine_changed:
        print("· engine sources changed, recompiling zenith…", flush=True)
        r = subprocess.run(["cmake", "--build", os.path.join(ROOT, "build")], cwd=ROOT,
                           capture_output=True, text=True)
        if r.returncode != 0:
            msg = "zenith failed to compile:\n" + (r.stdout + r.stderr)[-4000:]
            print(msg, flush=True)
            with STATE.lock:
                STATE.error = msg
                STATE.build += 1
            return

    target = out_dirs[STATE.build % 2]
    cmd = [os.path.join(ROOT, "build", "zenith"), "--config", args.config, "--output", target]
    if args.content:
        cmd += ["--content", args.content]
    if not args.no_drafts:
        cmd.append("--drafts")
    started = time.time()
    r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
    took = int((time.time() - started) * 1000)
    summary = r.stdout.strip().splitlines()[-1] if r.stdout.strip() else "build finished"
    summary = re.sub(r"\s*->.*$", "", summary)  # the temp output path is noise
    print(f"{time.strftime('%H:%M:%S')}  {summary}  ({took} ms)", flush=True)
    for line in r.stderr.strip().splitlines():
        print("          " + line, flush=True)
    with STATE.lock:
        if os.path.exists(os.path.join(target, "index.html")):
            STATE.site_dir = target
        STATE.error = r.stderr.strip() if r.returncode != 0 else ""
        STATE.build += 1


def watch(args, out_dirs):
    config = read_config(args.config)
    content = args.content or config.get("content", "content")
    images = os.path.join(content, "images") if args.content else config.get("images", os.path.join(content, "images"))
    watched_site = [os.path.join(ROOT, p) if not os.path.isabs(p) else p for p in (
        content, config.get("template", "src/templates"), config.get("assets", "assets"), images, args.config)]
    watched_engine = [os.path.join(ROOT, "src"), os.path.join(ROOT, "CMakeLists.txt")]

    site_state, engine_state = snapshot(watched_site), snapshot(watched_engine)
    while True:
        time.sleep(0.4)
        new_site, new_engine = snapshot(watched_site), snapshot(watched_engine)
        engine_changed = new_engine != engine_state
        if new_site != site_state or engine_changed:
            time.sleep(0.15)  # let editors finish writing
            site_state, engine_state = snapshot(watched_site), snapshot(watched_engine)
            run_build(args, out_dirs, engine_changed)


class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *a, **kw):
        super().__init__(*a, directory=STATE.site_dir, **kw)

    def log_message(self, *a):
        pass

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def do_GET(self):
        if self.path == "/__zenith":
            with STATE.lock:
                body = json.dumps({"build": STATE.build, "error": STATE.error}).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return

        path = self.translate_path(self.path)
        if os.path.isdir(path):
            if not self.path.split("?")[0].endswith("/"):
                return super().do_GET()  # let the base class redirect to the trailing slash
            path = os.path.join(path, "index.html")
        status = 200
        if not os.path.exists(path):
            path, status = os.path.join(self.directory, "404.html"), 404
        if path.endswith(".html") and os.path.exists(path):
            with open(path, "rb") as f:
                html = f.read()
            html = html.replace(b"</body>", RELOAD_SNIPPET + b"</body>", 1)
            self.send_response(status)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(html)))
            self.end_headers()
            self.wfile.write(html)
            return
        return super().do_GET()


def main():
    parser = argparse.ArgumentParser(description="Preview the site locally with live reload.")
    parser.add_argument("--port", type=int, default=8000)
    parser.add_argument("--config", default=os.path.join(ROOT, "config.yaml"))
    parser.add_argument("--content", help="content folder (default: the one in config.yaml)")
    parser.add_argument("--no-drafts", action="store_true", help="hide drafts, like the published site")
    parser.add_argument("--open", action="store_true", help="open the browser")
    args = parser.parse_args()
    args.config = os.path.abspath(args.config)
    if args.content:
        args.content = os.path.abspath(args.content)

    if not os.path.exists(os.path.join(ROOT, "build", "zenith")):
        print("zenith is not built yet; building…", flush=True)
        subprocess.run(["cmake", "-S", ROOT, "-B", os.path.join(ROOT, "build")], check=True)
        subprocess.run(["cmake", "--build", os.path.join(ROOT, "build")], check=True)

    tmp = tempfile.mkdtemp(prefix="zenith-preview-")
    out_dirs = [os.path.join(tmp, "a"), os.path.join(tmp, "b")]
    run_build(args, out_dirs, engine_changed=False)
    if STATE.site_dir is None:
        print("The first build failed; fix the error above and try again.")
        return 1

    server = None
    for port in range(args.port, args.port + 20):
        try:
            server = ThreadingHTTPServer(("127.0.0.1", port), Handler)
            break
        except OSError:
            continue
    if server is None:
        print(f"No free port between {args.port} and {args.port + 19}.")
        return 1

    url = f"http://localhost:{server.server_address[1]}/"
    print(f"\nPreviewing at {url}  ({'drafts hidden' if args.no_drafts else 'drafts included'})")
    print("Edit and save any post; the page reloads by itself. Ctrl+C to stop.\n", flush=True)
    threading.Thread(target=watch, args=(args, out_dirs), daemon=True).start()
    if args.open:
        webbrowser.open(url)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopped.")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
