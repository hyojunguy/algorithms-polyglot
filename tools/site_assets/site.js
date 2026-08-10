// Progressive enhancement only. Every page is complete without this file:
// the tables are already rendered, the theme already follows the OS.
(function () {
  "use strict";

  // --- theme ---------------------------------------------------------------
  var root = document.documentElement;
  var btn = document.querySelector("[data-theme-toggle]");
  if (btn) {
    btn.addEventListener("click", function () {
      var explicit = root.dataset.theme;
      var current =
        explicit ||
        (window.matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light");
      var next = current === "dark" ? "light" : "dark";
      root.dataset.theme = next;
      try {
        localStorage.setItem("apg-theme", next);
      } catch (e) {
        /* private mode: the toggle still works for this page view */
      }
    });
  }

  // --- table filter --------------------------------------------------------
  // Matches against a precomputed data-search attribute rather than cell text, so
  // markup inside a cell can never make a row unfindable.
  document.querySelectorAll("input[data-filter]").forEach(function (input) {
    var table = document.querySelector(input.getAttribute("data-filter"));
    if (!table) return;
    var rows = Array.prototype.slice.call(table.tBodies[0].rows);
    var counter = document.querySelector(
      '[data-count-for="' + input.getAttribute("data-filter") + '"]'
    );

    function apply() {
      var q = input.value.trim().toLowerCase();
      var shown = 0;
      rows.forEach(function (tr) {
        var hay = tr.getAttribute("data-search") || tr.textContent.toLowerCase();
        var hit = !q || hay.indexOf(q) !== -1;
        tr.hidden = !hit;
        if (hit) shown++;
      });
      if (counter) counter.textContent = shown + " / " + rows.length;
    }

    input.addEventListener("input", apply);
    apply();
  });

  // --- language tabs -------------------------------------------------------
  // Without this file every panel renders stacked and the page is still whole;
  // with it, one language shows at a time. Selection is remembered so a reader
  // comparing Rust across ten pages doesn't re-click on each one.
  var saved = null;
  try { saved = localStorage.getItem("apg-lang"); } catch (e) { /* private mode */ }

  document.querySelectorAll("[data-codetabs]").forEach(function (box) {
    var tabs = Array.prototype.slice.call(box.querySelectorAll('[role="tab"]'));
    var panels = Array.prototype.slice.call(box.querySelectorAll('[role="tabpanel"]'));
    if (!tabs.length) return;
    box.classList.add("js");

    function select(tab, remember) {
      tabs.forEach(function (t) { t.setAttribute("aria-selected", t === tab ? "true" : "false"); });
      panels.forEach(function (p) { p.hidden = p.id !== tab.getAttribute("aria-controls"); });
      if (remember) {
        try { localStorage.setItem("apg-lang", tab.textContent.trim()); } catch (e) { /* ok */ }
      }
    }

    var initial = tabs[0];
    if (saved) {
      var hit = tabs.filter(function (t) { return t.textContent.trim() === saved; })[0];
      if (hit) initial = hit;
    }
    select(initial, false);

    tabs.forEach(function (tab, i) {
      tab.addEventListener("click", function () { select(tab, true); });
      tab.addEventListener("keydown", function (e) {
        var j = e.key === "ArrowRight" ? i + 1 : e.key === "ArrowLeft" ? i - 1 : null;
        if (j === null) return;
        e.preventDefault();
        var next = tabs[(j + tabs.length) % tabs.length];
        next.focus();
        select(next, true);
      });
    });
  });
})();
