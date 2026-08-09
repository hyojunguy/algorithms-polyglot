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
})();
