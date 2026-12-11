(function () {
  'use strict';

  var root = document.documentElement;

  /* ---------- Theme ----------
     The initial theme is set by an inline script in <head> (no flash).
     Until the reader picks one, the site follows the OS setting. */

  var toggle = document.querySelector('.theme-toggle');
  var media = window.matchMedia('(prefers-color-scheme: dark)');

  function stored() {
    try { return localStorage.getItem('theme'); } catch (e) { return null; }
  }

  function apply(theme) {
    root.setAttribute('data-theme', theme);
    if (toggle) {
      toggle.setAttribute('aria-label', theme === 'dark' ? 'Switch to light theme' : 'Switch to dark theme');
    }
  }

  apply(root.getAttribute('data-theme') || (media.matches ? 'dark' : 'light'));

  if (toggle) {
    toggle.addEventListener('click', function () {
      var next = root.getAttribute('data-theme') === 'dark' ? 'light' : 'dark';
      apply(next);
      try { localStorage.setItem('theme', next); } catch (e) {}
    });
  }

  var onSystemChange = function (e) {
    var t = stored();
    if (t !== 'light' && t !== 'dark') apply(e.matches ? 'dark' : 'light');
  };
  if (media.addEventListener) media.addEventListener('change', onSystemChange);

  /* ---------- Syntax highlighting ----------
     Only fenced blocks that name a language (```c, ```go …) are highlighted.
     Plain ``` blocks (diagrams, output) are left exactly as written. */

  if (window.hljs) {
    window.hljs.configure({ cssSelector: 'pre code[class*="language-"]', ignoreUnescapedHTML: true });
    window.hljs.highlightAll();
  }

  /* ---------- Copy buttons on code blocks ---------- */

  if (navigator.clipboard) {
    document.querySelectorAll('.prose pre > code').forEach(function (code) {
      var pre = code.parentNode;
      var wrap = document.createElement('div');
      wrap.className = 'codeblock';
      pre.parentNode.insertBefore(wrap, pre);
      wrap.appendChild(pre);

      var button = document.createElement('button');
      button.type = 'button';
      button.className = 'copy-button';
      button.textContent = 'Copy';
      button.setAttribute('aria-label', 'Copy code to clipboard');
      button.addEventListener('click', function () {
        navigator.clipboard.writeText(code.innerText.replace(/\n$/, '')).then(function () {
          button.textContent = 'Copied';
          setTimeout(function () { button.textContent = 'Copy'; }, 1600);
        });
      });
      wrap.appendChild(button);
    });
  }
})();
