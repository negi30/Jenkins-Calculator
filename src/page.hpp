#pragma once

namespace calc {

inline constexpr const char* kPage = R"html(<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Calculator</title>
<style>
  :root { color-scheme: light dark; }
  body { font: 18px/1.5 system-ui, sans-serif; max-width: 30rem; margin: 4rem auto; padding: 0 1rem; }
  form { display: flex; gap: .5rem; }
  input { flex: 1; min-width: 0; }
  input, button { font: inherit; padding: .5rem .75rem; }
  output { display: block; min-height: 3rem; margin-top: 1rem; font-size: 1.5rem; overflow-wrap: anywhere; }
</style>
<h1>Calculator</h1>
<form>
  <input name="expr" aria-label="Expression" placeholder="(2 + 3) * 4" maxlength="256" autocomplete="off" required autofocus>
  <button>Calculate</button>
</form>
<output aria-live="polite"></output>
<p><small id="version"></small></p>
<script>
  const form = document.querySelector("form");
  const output = document.querySelector("output");
  form.addEventListener("submit", async (event) => {
    event.preventDefault();
    try {
      const reply = await fetch("/calculate", { method: "POST", body: form.expr.value });
      const data = await reply.json();
      output.textContent = reply.ok ? data.result
        : data.error + ("position" in data ? ` (character ${data.position + 1})` : "");
    } catch {
      output.textContent = "Could not reach the server. Try again.";
    }
  });
  fetch("/version").then((r) => r.json())
    .then((d) => { document.querySelector("#version").textContent = `Version ${d.version}`; })
    .catch(() => {});
</script>
</html>
)html";

}  // namespace calc
