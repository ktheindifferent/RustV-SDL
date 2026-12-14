// SPDX-License-Identifier: Zlib
// Run the built palette or input probes on a synthetic origin. No web server,
// credentials, controller or physical display is needed.
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { createRequire } from "node:module";
import { basename, extname, join, dirname } from "node:path";
import { setTimeout as delay } from "node:timers/promises";

const html = process.argv[2];
const focus = process.argv[3] === "--focus";
const contacts = process.argv[3] === "--contacts";
if (!html) throw new Error("Usage: node tests/web_client.mjs APP.html [--focus|--contacts]");
const stem = basename(html, extname(html));
const origin = "https://sdl.test";
const files = new Map();
for (const [name, contentType] of [
  [basename(html), "text/html"],
  [stem + ".rustv.js", "text/javascript"],
  [stem + ".rustv.wasm", "application/wasm"],
]) {
  files.set("/" + name, { contentType, body: await readFile(join(dirname(html), name)) });
}

const { chromium, firefox } = createRequire(import.meta.url)("playwright");
const name = process.env.SDL_BROWSER || "chromium";
const headless = process.env.SDL_HEADFUL !== "1";
if (!["chromium", "firefox"].includes(name)) throw new Error("SDL_BROWSER must be chromium or firefox");
const browser = name === "firefox" ? await firefox.launch({ headless }) : await chromium.launch({
  headless, executablePath: process.env.CHROMIUM || undefined,
  args: ["--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--disable-dev-shm-usage"],
});
try {
  const page = await browser.newPage({
    hasTouch: true, viewport: { width: 1040, height: 620 }, serviceWorkers: "block",
  });
  const problems = [];
  let ranProbe = false;
  const trace = [];
  page.on("pageerror", error => problems.push(error.message));
  page.on("console", message => {
    if (contacts && /^(Contact |Pressure |Tilt )/.test(message.text())) trace.push(message.text());
    if (message.text() === "Relative mouse focus passed") ranProbe = true;
    if (message.type() === "error") problems.push(message.text());
  });
  await page.route("**/*", route => {
    const url = new URL(route.request().url());
    const file = url.origin === origin && files.get(decodeURIComponent(url.pathname));
    if (file) return route.fulfill(file);
    problems.push("Unexpected request " + url.href);
    return route.abort();
  });
  await page.goto(origin + "/" + encodeURIComponent(basename(html)));
  const canvas = page.locator("#canvas");
  async function check(expected) {
    let color;
    const end = Date.now() + 30_000;
    do {
      assert.deepEqual(problems, []);
      // A WebGL drawing buffer can be cleared after compositing. Read a
      // pixel from the frame as the user saw it instead.
      const pixels = await canvas.screenshot();
      color = await page.evaluate(async (encoded) => {
        const bytes = Uint8Array.from(atob(encoded), c => c.charCodeAt(0));
        const bitmap = await createImageBitmap(new Blob([bytes], { type: "image/png" }));
        const out = document.createElement("canvas").getContext("2d");
        out.drawImage(bitmap, bitmap.width / 2, bitmap.height * 0.4, 1, 1, 0, 0, 1, 1);
        bitmap.close();
        return [...out.getImageData(0, 0, 1, 1).data].slice(0, 3);
      }, pixels.toString("base64"));
      if (color.every((value, i) => Math.abs(value - expected[i]) <= 1)) {
        console.log("Palette RGB", color.join(", "));
        return;
      }
      await delay(100);
    } while (Date.now() < end);
    assert.deepEqual(color, expected);
  }
  if (contacts) {
    await page.waitForFunction(() => typeof document.querySelector("#canvas")
      .sdlEventHandlerPointerGeneric === "function");
    await canvas.evaluate(element => {
      const rect = element.getBoundingClientRect();
      function send(type, pointerId, x, y, pressure, pen = false) {
        const held = type === "pointerdown" || type === "pointermove";
        element.dispatchEvent(new PointerEvent(type, {
          pointerId, pointerType: pen ? "pen" : "touch", bubbles: true, cancelable: true,
          button: type === "pointermove" ? -1 : 0, buttons: held ? 1 : 0,
          clientX: rect.left + x * (rect.width - 1), clientY: rect.top + y * (rect.height - 1),
          pressure, tiltX: pen && held ? -23 : 0,
        }));
      }
      send("pointerdown", 11, 0.25, 0.75, 0.25);
      send("pointerdown", 29, 0.75, 0.25, 0.5);
      send("pointermove", 11, 0.25, 0.75, 0.625); // pressure alone
      send("pointermove", 29, 0.5, 0.5, 0.75);
      send("pointercancel", 11, 0.25, 0.75, 0);
      send("pointerleave", 11, 0.25, 0.75, 0);
      send("pointerup", 11, 0.25, 0.75, 0); // stale release must stay silent
      send("pointerup", 29, 0.5, 0.5, 0);
      // An up event can carry one last change of position. Exercise the
      // maximum signed DOM ID and an ID whose unsigned bits are all set.
      send("pointerdown", 2147483647, 0.25, 0.5, 0.875);
      send("pointerdown", -1, 0.5, 0.5, 0.125);
      send("pointerup", 2147483647, 0.75, 0.5, 0);
      send("pointerup", -1, 0.5, 0.5, 0);
      send("pointerenter", 31, 0.1, 0.4, 0, true);
      send("pointerdown", 31, 0.1, 0.4, 0.375, true);
      send("pointerup", 31, 0.1, 0.4, 0, true);
      send("pointerleave", 31, 0.1, 0.4, 0, true);
    });
    await page.keyboard.press("Escape");
  } else if (!focus) {
    await check([48, 208, 191]);
    await canvas.click();
    await check([255, 168, 91]);
    await page.keyboard.press("Space");
    await check([180, 153, 244]);
    await canvas.tap();
    await check([254, 119, 126]);
    await page.keyboard.press("Escape");
  }
  await page.waitForFunction(() => document.querySelector("#status").textContent.startsWith("Application "));
  assert.deepEqual(problems, []);
  assert.equal(await page.locator("#status").textContent(), "Application closed.");
  if (focus) assert.equal(ranProbe, true, "Expected the relative mouse focus probe");
  if (contacts) {
    const expected = [
      ["down", 12, 0.25, 0.75, 0, 0, 0.25],
      ["down", 30, 0.75, 0.25, 0, 0, 0.5],
      ["move", 12, 0.25, 0.75, 0, 0, 0.625],
      ["move", 30, 0.5, 0.5, -0.25, 0.25, 0.75],
      ["cancel", 12, 0.25, 0.75, 0, 0, 0],
      ["up", 30, 0.5, 0.5, 0, 0, 0],
      ["down", 2147483648, 0.25, 0.5, 0, 0, 0.875],
      ["down", 4294967296, 0.5, 0.5, 0, 0, 0.125],
      ["move", 2147483648, 0.75, 0.5, 0.5, 0, 0.875],
      ["up", 2147483648, 0.75, 0.5, 0, 0, 0],
      ["up", 4294967296, 0.5, 0.5, 0, 0, 0],
    ];
    console.log(trace.join("\n"));
    const touches = trace.filter(text => text.startsWith("Contact "));
    assert.equal(touches.length, expected.length);
    for (const [row, line] of touches.entries()) {
      const [, phase, id, ...fields] = line.split(" ");
      const [kind, finger, ...values] = expected[row];
      assert.equal(phase, kind);
      assert.equal(Number(id), finger);
      assert.equal(fields.length, values.length);
      for (const [i, value] of values.entries()) {
        // Some browser backends round synthesized client coordinates to CSS pixels.
        const tolerance = i < 4 ? 0.01 : 1e-6;
        assert.ok(Math.abs(Number(fields[i]) - value) <= tolerance, line);
      }
    }
    assert.ok(trace.includes("Pressure 0.375"));
    assert.ok(trace.includes("Tilt -23"));
    console.log("Independent fingers, pressure changes, cancellation and pen axes passed");
  } else {
    console.log(focus ? "Canvas focus and recapture passed" : "Mouse, keyboard, touch and clean shutdown passed");
  }
} finally {
  await browser.close();
}
