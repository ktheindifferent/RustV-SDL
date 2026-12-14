// SPDX-License-Identifier: Zlib
// Run the built palette example on a synthetic origin. No web server,
// credentials, controller or physical display is needed.
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { createRequire } from "node:module";
import { basename, extname, join, dirname } from "node:path";
import { setTimeout as delay } from "node:timers/promises";

const html = process.argv[2];
const focus = process.argv[3] === "--focus";
if (!html) throw new Error("Usage: node tests/web_client.mjs APP.html [--focus]");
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
  page.on("pageerror", error => problems.push(error.message));
  page.on("console", message => {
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
  if (!focus) {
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
  console.log(focus ? "Canvas focus and recapture passed" : "Mouse, keyboard, touch and clean shutdown passed");
} finally {
  await browser.close();
}
