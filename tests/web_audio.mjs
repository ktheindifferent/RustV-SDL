// SPDX-License-Identifier: Zlib
// Deterministic Web Audio and microphone permission fixture. Use real stereo
// AudioBuffers, but never request access to the browser's audio devices.
export function installAudioFixture() {
  const check = (value, reason) => {
    if (!value) throw new Error(reason);
  };
  const requests = [], nodes = [], tracks = [], contexts = [];
  const intervals = new Map();
  const interval = window.setInterval.bind(window);
  const clear = window.clearInterval.bind(window);
  let failContext = false, failProcessor = false, oldOutput, oldTimer, oldInput;
  let oldCapture, captureTimer, denial = false, next = -1;
  const sdl = () => window.Module?.SDL3;

  window.setInterval = (fn, delay, ...args) => {
    if (!sdl()?.audioContext) return interval(fn, delay, ...args);
    // Keep a handle to callbacks that could have been queued before close.
    intervals.set(--next, fn);
    return next;
  };
  window.clearInterval = id => {
    if (!intervals.delete(id)) clear(id);
  };
  const devices = {
    getUserMedia(options) {
      check(options.audio && !options.video, "unexpected media request");
      return new Promise((resolve, reject) => requests.push({ resolve, reject }));
    },
  };
  Object.defineProperty(navigator, "mediaDevices", { value: devices });
  function stream() {
    const track = { stops: 0, stop() { this.stops++; } };
    tracks.push(track);
    return { getTracks: () => [track] };
  }
  function node() {
    const n = {
      connected: false,
      connect() { this.connected = true; },
      disconnect() { this.connected = false; },
    };
    nodes.push(n);
    return n;
  }
  const buffer = (channels, length, rate = 48000) =>
    new AudioBuffer({ numberOfChannels: channels, length, sampleRate: rate });
  window.AudioContext = class {
    constructor() {
      if (failContext) throw new Error("context creation refused");
      contexts.push(this);
      this.sampleRate = 48000;
      this.state = "suspended";
      this.destination = {};
    }
    createScriptProcessor(length, inputs, outputs) {
      if (failProcessor) throw new Error("node creation refused");
      return Object.assign(node(), { length, inputs, outputs });
    }
    createMediaStreamSource(value) { return Object.assign(node(), { stream: value }); }
    createBuffer(...args) { return buffer(...args); }
    async resume() { this.state = "running"; }
    async close() { this.state = "closed"; }
  };
  const all = (data, index, value) => data.getChannelData(index).every(v => v === value);
  window.audioTest = step => {
    const { audioContext, audio_playback: out, audio_recording: input } = sdl() || {};
    switch (step) {
      case "ready":
        return navigator.mediaDevices === devices;
      case "failContext":
        failContext = true;
        break;
      case "failProcessor":
        check(!audioContext && !out && !input, "context failure retained an endpoint");
        failContext = false;
        failProcessor = true;
        break;
      case "closed":
        failProcessor = false;
        check(!audioContext && !out && !input, "last close retained a device");
        check(!intervals.size && nodes.every(n => !n.connected && !n.onaudioprocess), "active callbacks");
        check(contexts.length && contexts.every(c => c.state === "closed"), "unclosed context");
        check(tracks.every(t => t.stops === 1), "recording track lifetime");
        break;
      case "keepOutput":
        check(!input && out.scriptProcessorNode.connected, "unexpected recording endpoint");
        oldOutput = out.scriptProcessorNode.onaudioprocess;
        oldTimer = intervals.get(out.silenceTimer);
        break;
      case "staleOutput": {
        const outputBuffer = buffer(2, out.scriptProcessorNode.length);
        oldTimer();
        oldOutput({ outputBuffer });
        check(all(outputBuffer, 0, 0) && all(outputBuffer, 1, 0), "late playback");
        check(intervals.has(out.silenceTimer), "stale callback cleared a new timer");
        break;
      }
      case "output": {
        const outputBuffer = buffer(2, out.scriptProcessorNode.length);
        out.scriptProcessorNode.onaudioprocess({ outputBuffer });
        check(!out.currentPlaybackBuffer && out.silenceTimer === undefined, "retained playback data");
        check(all(outputBuffer, 0, 0.25) && all(outputBuffer, 1, -0.5), "incorrect stereo playback");
        break;
      }
      case "silence":
        check(out && input && requests.length === 1, "duplex open");
        oldCapture = intervals.get(input.silenceTimer);
        oldCapture();
        break;
      case "grantBoth":
        check(out && requests.length === 2 && intervals.size === 1, "capture reopen");
        captureTimer = intervals.get(input.silenceTimer);
        oldCapture();
        requests[0].resolve(stream());
        requests[1].resolve(stream());
        break;
      case "record": {
        const processor = input.scriptProcessorNode;
        if (!processor) return false;
        check(tracks[0].stops === 1 && tracks[1].stops === 0, "stale stream crossed devices");
        check(processor.connected && input.mediaStreamNode.connected && !intervals.size, "capture nodes");
        const inputBuffer = buffer(2, processor.length);
        const outputBuffer = buffer(1, processor.length);
        inputBuffer.getChannelData(0).fill(-0.25);
        inputBuffer.getChannelData(1).fill(0.75);
        outputBuffer.getChannelData(0).fill(1);
        const saved = processor.onaudioprocess;
        oldInput = () => saved({ inputBuffer, outputBuffer });
        captureTimer();
        oldInput();
        check(!input.currentRecordingBuffer && all(outputBuffer, 0, 0), "microphone feedback");
        break;
      }
      case "deny":
        check(requests.length === 3 && tracks[1].stops === 1, "active track not stopped");
        oldInput();
        requests[2].reject(new Error("recording permission denied"));
        queueMicrotask(() => { denial = true; });
        break;
      case "denied":
        if (!denial) return false;
        check(out && !input.stream && intervals.size === 1, "missing silence after denial");
        intervals.get(input.silenceTimer)();
        break;
      default:
        throw new Error("unknown test step");
    }
    return true;
  };
}
