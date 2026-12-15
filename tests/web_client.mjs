// SPDX-License-Identifier: Zlib
// Run the built palette or browser probes on a synthetic origin. No web server,
// credentials, controller or physical display is needed.
import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { createRequire } from "node:module";
import { basename, extname, join, dirname } from "node:path";
import { setTimeout as delay } from "node:timers/promises";

const html = process.argv[2];
const focus = process.argv[3] === "--focus";
const contacts = process.argv[3] === "--contacts";
const failure = process.argv[3] === "--failure";
const timers = process.argv[3] === "--timers";
const recovery = process.argv[3] === "--recovery";
const context = process.argv[3] === "--context";
const gamepad = process.argv[3] === "--gamepad";
const storage = process.argv[3] === "--storage";
const properties = process.argv[3] === "--properties";
const asyncio = process.argv[3] === "--asyncio";
const filesystem = process.argv[3] === "--filesystem";
const camera = process.argv[3] === "--camera";
const audio = process.argv[3] === "--audio";
if (!html || (process.argv[3] && !(focus || contacts || failure || timers || recovery || context || audio || camera || gamepad || storage || filesystem || asyncio || properties))) {
  throw new Error("Usage: node tests/web_client.mjs APP.html [--focus|--contacts|--failure|--timers|--recovery|--context|--audio|--camera|--gamepad|--storage|--filesystem|--asyncio|--properties]");
}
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
  if (gamepad) {
    const { installGamepadFixture } = await import("./web_gamepad.mjs");
    await page.addInitScript(installGamepadFixture);
  }
  if (camera) {
    const { installCameraFixture } = await import("./web_camera.mjs");
    await page.addInitScript(installCameraFixture);
  }
  if (audio) {
    const { installAudioFixture } = await import("./web_audio.mjs");
    await page.addInitScript(installAudioFixture);
  }
  if (context) {
    const file = files.get("/" + basename(html));
    file.body = file.body.toString("utf8").replace("<body>", `<body>
      <canvas id="compact"></canvas><canvas id="normal"></canvas><canvas id="invalid"></canvas>`);
    await page.addInitScript(() => {
      window.requestedContexts = [];
      window.FileReader = class extends FileReader {
        readAsArrayBuffer(file) {
          if (file.name !== "late") return super.readAsArrayBuffer(file);
          window.resumeRead = () => {
            Object.defineProperty(this, "result", { value: new ArrayBuffer(2) });
            this.onload();
            this.onerror();
          };
        }
      };
      window.dropOn = (id, value, name) => {
        const dataTransfer = new DataTransfer();
        if (name) dataTransfer.items.add(new File([value], name));
        else dataTransfer.setData("text/plain", value);
        const event = new Event("drop", { cancelable: true });
        Object.defineProperty(event, "dataTransfer", { value: dataTransfer });
        return !document.getElementById(id).dispatchEvent(event);
      };
      const open = HTMLCanvasElement.prototype.getContext;
      HTMLCanvasElement.prototype.getContext = function(type, config, ...args) {
        const gl = open.call(this, type, config, ...args);
        if (type === "webgl2" && this.id && gl && config) {
          const { preserveDrawingBuffer, powerPreference } = config;
          window.requestedContexts.push([this.id, preserveDrawingBuffer, powerPreference,
            gl.getContextAttributes().preserveDrawingBuffer]);
        }
        return gl;
      };
    });
  }
  if (timers) await page.addInitScript(() => {
    const start = window.setInterval.bind(window);
    const cancel = window.clearInterval.bind(window);
    const pending = new Set();
    let scheduled = 0;
    window.setInterval = (cb, ms, ...args) => {
      const id = start(cb, ms, ...args);
      if (ms === 2147483647) {
        pending.add(id);
        scheduled++;
      }
      return id;
    };
    window.clearInterval = id => {
      pending.delete(id);
      cancel(id);
    };
    window.timerCounts = () => [scheduled, pending.size];
  });
  page.on("pageerror", error => problems.push(error.message));
  page.on("console", message => {
    if (recovery && message.text().startsWith("Recovery ")) trace.push(message.text());
    if (contacts && /^(Contact |Pressure |Tilt |Pen )/.test(message.text())) trace.push(message.text());
    if (message.text() === "Relative mouse focus passed") ranProbe = true;
    if (message.text() === "Timer callbacks passed") ranProbe = true;
    if (properties && message.text() === "Property values, enumeration, copies and cleanup passed") ranProbe = true;
    if (asyncio && message.text() === "Async writes, final read, deferred closes and 32 file loads passed") ranProbe = true;
    if (filesystem && message.text() === "144 directory and storage glob checks passed") ranProbe = true;
    if (storage && message.text() === "Storage callbacks, files, directories, globs and title overrides passed") {
      ranProbe = true;
    }
    if (gamepad && message.text() === "Browser gamepad passed") ranProbe = true;
    if (camera && message.text() === "Browser camera devices passed") ranProbe = true;
    if (audio && message.text() === "Web Audio devices passed") ranProbe = true;
    if (context && message.text() === "WebGL context options passed") ranProbe = true;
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
  if (failure) {
    await page.waitForFunction(() => typeof document.querySelector("#canvas")
      .sdlEventHandlerPointerGeneric === "function");
    await page.keyboard.press("f");
  } else if (contacts) {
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

      // A platform gesture can interrupt a stroke while the tip and a
      // barrel button are held. There is no matching pointerup. A second
      // leave can follow the cancel, even before SDL pumps events.
      const stylus = (type, button, buttons, pressure = 0) => {
        element.dispatchEvent(new PointerEvent(type, {
          pointerId: 31, pointerType: "pen", button, buttons, pressure,
          tiltX: pressure ? 27 : 0, bubbles: true,
          clientX: rect.left + 42, clientY: rect.top + 16,
        }));
      };
      stylus("pointerenter", -1, 0);
      stylus("pointerdown", 0, 1, 0.625);
      stylus("pointermove", 2, 3, 0.625);
      stylus("pointercancel", -1, 0, 0.625);
      stylus("pointerleave", -1, 0);
      stylus("pointerup", 0, 0); // a delayed release must not reenter
      stylus("pointerenter", -1, 0);
      stylus("pointerdown", 0, 1, 0.625);
      stylus("pointerup", 0, 0);
      stylus("pointerleave", -1, 0);
      // Losing the eraser outside the canvas can leave all button bits set.
      stylus("pointerenter", -1, 0);
      stylus("pointerdown", 5, 32, 0.875);
      stylus("pointerleave", -1, 32, 0.875);
      stylus("pointerenter", -1, 0);
      stylus("pointerdown", 5, 32, 0.875);
      stylus("pointerup", 5, 0);
      stylus("pointerleave", -1, 0);
    });
    await page.keyboard.press("Escape");
  } else if (recovery) {
    await check([48, 208, 191]);
    // A resize notification need not resize the drawing buffer. Setting
    // either dimension again erases an idle app's last composited frame.
    const changes = await canvas.evaluate(async element => {
      const writes = [];
      const observer = new MutationObserver(records => {
        for (const row of records) writes.push(row.attributeName);
      });
      observer.observe(element, { attributeFilter: ["width", "height"] });
      for (let i = 0; i < 4; i++) {
        window.dispatchEvent(new Event("resize"));
        await new Promise(requestAnimationFrame);
      }
      observer.disconnect();
      return writes;
    });
    assert.deepEqual(changes, [], "SDL cleared an unchanged backing store");
    await check([48, 208, 191]);
    console.log("Idle frame survived four matching resize events");
    // A real size change must still reach the backing store. The texture
    // remains locked across both changes and the first WebGL interruption.
    for (const [key, width, height] of [["r", 384, 216], ["t", 320, 180]]) {
      await page.keyboard.press(key);
      await page.waitForFunction(([w, h]) => {
        const element = document.getElementById("canvas");
        return element.width === w && element.height === h;
      }, [width, height]);
    }
    console.log("Explicit SDL window sizes reached the canvas");
    async function interrupt(fail) {
      await canvas.evaluate(async (element, fail) => {
        const gl = element.getContext("webgl2") || element.getContext("webgl");
        const reset = gl.getExtension("WEBGL_lose_context");
        if (!reset) throw new Error("Missing WEBGL_lose_context");
        const event = name => new Promise((resolve, reject) => {
          const timer = setTimeout(() => reject(new Error("Missing " + name)), 20_000);
          element.addEventListener(name, e => {
            clearTimeout(timer);
            resolve(e);
          }, { once: true });
        });
        const lost = event("webglcontextlost");
        reset.loseContext();
        if (!(await lost).defaultPrevented) throw new Error("SDL did not request restoration");
        await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)));
        const restored = event("webglcontextrestored");
        // Reject one target after a real restore. SDL must signal a
        // permanent loss and permit clean shutdown of partial storage.
        const checkStatus = gl.checkFramebufferStatus;
        let rejected = false;
        if (fail) gl.checkFramebufferStatus = () => {
          rejected = true;
          return gl.FRAMEBUFFER_INCOMPLETE_ATTACHMENT;
        };
        try {
          reset.restoreContext();
          await restored;
          if (fail && !rejected) throw new Error("Expected a target allocation attempt");
        } finally {
          if (fail) gl.checkFramebufferStatus = checkStatus;
        }
      }, fail);
    }
    for (const color of [[255, 168, 91], [180, 153, 244]]) {
      await interrupt(false);
      await check(color);
      assert.equal(await canvas.evaluate(element => {
        const gl = element.getContext("webgl2") || element.getContext("webgl");
        return gl.getError();
      }), 0);
    }
    await page.keyboard.press("Space");
    await check([254, 119, 126]);
    await interrupt(true);
  } else if (context) {
    await page.waitForFunction(() => window.requestedContexts.length === 4);
    const closed = page.waitForEvent("console", msg => msg.text() === "Compact canvas closed");
    assert.deepEqual(await page.evaluate(() => [
      window.dropOn("compact", "ignored", "late"),
      window.dropOn("compact", "first", "same.txt"),
    ]), [true, true]);
    await closed;
    assert.deepEqual(await page.evaluate(() => {
      window.resumeRead();
      return [
        window.dropOn("compact", "gone"), window.dropOn("normal", "normal"),
        window.dropOn("canvas", "second", "same.txt"),
      ];
    }), [false, true, true]);
  } else if (!focus && !timers && !audio && !camera && !gamepad && !storage && !filesystem && !asyncio && !properties) {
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
  if (contacts) console.log(trace.join("\n"));
  assert.deepEqual(problems, []);
  assert.equal(await page.locator("#status").textContent(),
    failure ? "Application stopped with an error." : "Application closed.");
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
    assert.deepEqual(trace.filter(text => text.startsWith("Pen ")), [
      "Pen in", "Pen tip down", "Pen tip up", "Pen out",
      "Pen in", "Pen tip down", "Pen button 1 down", "Pen button 1 up", "Pen out", "Pen tip up",
      "Pen in", "Pen tip down", "Pen tip up", "Pen out",
      "Pen in", "Pen eraser down", "Pen out", "Pen eraser up",
      "Pen in", "Pen eraser down", "Pen eraser up", "Pen out",
    ]);
    assert.deepEqual(trace.filter(text => text.startsWith("Pressure ")), [
      "Pressure 0.375", "Pressure 0", "Pressure 0.625", "Pressure 0",
      "Pressure 0.625", "Pressure 0", "Pressure 0.875", "Pressure 0",
      "Pressure 0.875", "Pressure 0",
    ]);
    assert.ok(trace.includes("Tilt -23"));
    assert.equal(trace.filter(text => text === "Tilt 27").length, 4);
    console.log("Independent fingers, pressure, cancellation, pen reentry and eraser passed");
  } else if (recovery) {
    assert.deepEqual(trace, [
      ...[0, 1, 2, 3].map(i => "Recovery frame " + i),
      "Recovery stopped after framebuffer failure",
    ]);
    assert.ok(await canvas.evaluate(element =>
      element.dispatchEvent(new Event("webglcontextlost", { cancelable: true }))),
    "SDL left a context callback on the canvas after shutdown");
    console.log("Two WebGL resets, streaming lock, active target, input and failed restore cleanup passed");
  } else if (context) {
    assert.ok(ranProbe, "Missing retained pixel check");
    assert.deepEqual(await page.evaluate(() => window.requestedContexts), [
      ["canvas", true, "high-performance", true],
      ["compact", false, "low-power", false],
      ["normal", false, "default", false],
      ["invalid", false, "default", false],
    ]);
    assert.equal(await page.evaluate(() => [...document.querySelectorAll("canvas")].every(canvas =>
      ["dragover", "drop", "dragend", "dragleave"].every(type =>
        canvas.dispatchEvent(new Event(type, { cancelable: true }))))), true);
    console.log("Four contexts, retained pixels, window-local files, late reads and shutdown passed");
  } else if (properties) {
    assert.equal(ranProbe, true, "Expected the property probe");
    console.log("Property values, enumeration, copies and cleanup passed");
  } else if (asyncio) {
    assert.equal(ranProbe, true, "Expected the asynchronous file probe");
    console.log("Async writes, final read, deferred closes and 32 file loads passed");
  } else if (filesystem) {
    assert.equal(ranProbe, true, "Expected the filesystem probe");
    console.log("File and storage names matched through four Unicode roots");
  } else if (storage) {
    assert.equal(ranProbe, true, "Expected the storage probe");
    console.log("Storage callbacks and the in-memory filesystem passed");
  } else if (gamepad) {
    assert.equal(ranProbe, true, "Expected the gamepad probe");
    console.log("Held controls, hotplug, 64 buttons, two rumble modes and rejections passed");
  } else if (camera) {
    assert.equal(ranProbe, true, "Expected the camera lifecycle probe");
    console.log("Camera denial, late tracks, scaling, two capture sizes and close passed");
  } else if (audio) {
    assert.equal(ranProbe, true, "Expected the audio device lifecycle probe");
    console.log("Stereo samples, denial, reopen, late callbacks and device shutdown passed");
  } else if (timers) {
    assert.equal(ranProbe, true, "Expected the timer callbacks to complete");
    assert.deepEqual(await page.evaluate(() => window.timerCounts()), [2, 0]);
    console.log("Timer rescheduling, removal, long delays and shutdown passed");
  } else if (failure) {
    console.log("The callback returned SDL_APP_FAILURE and the application exited with an error");
  } else {
    console.log(focus ? "Canvas focus and recapture passed" : "Mouse, keyboard, touch and clean shutdown passed");
  }
} finally {
  await browser.close();
}
