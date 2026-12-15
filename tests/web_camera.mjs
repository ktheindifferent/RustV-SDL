// SPDX-License-Identifier: Zlib
// Exercise real HTML video playback and canvas reads using local test
// patterns. No call is forwarded to the browser's media devices.
export function installCameraFixture() {
  const check = (value, reason) => {
    if (!value) throw new Error(reason);
  };
  const requests = [], tracks = [];
  const devices = {
    getUserMedia(options) {
      check(options.video && !options.audio, "unexpected media request");
      return new Promise((resolve, reject) => requests.push({ options, resolve, reject }));
    },
  };
  Object.defineProperty(navigator, "mediaDevices", { value: devices });

  function stream(color, width, height) {
    const canvas = document.createElement("canvas");
    canvas.width = width;
    canvas.height = height;
    const context = canvas.getContext("2d");
    const source = canvas.captureStream(30);
    const [track] = source.getVideoTracks();
    tracks.push(track);
    const paint = () => {
      if (track.readyState !== "live") return;
      context.fillStyle = color;
      context.fillRect(0, 0, width, height);
      requestAnimationFrame(paint);
    };
    paint();
    // Some browsers give only metadata from the video element. Test both
    // that route and the camera settings, including fractional frame rates.
    Object.defineProperty(track, "getSettings", {
      value: () => color === "blue" ? {} : { width, height, frameRate: 29.97 },
    });
    return source;
  }

  window.cameraTest = action => {
    if (action === "ready") return navigator.mediaDevices === devices;
    if (action === "waiting") return requests.length === 1;
    if (action === "deny") {
      if (requests.length < 2) return false;
      const [first, second] = requests;
      first.resolve(stream("gray", 48, 24));
      second.reject(new DOMException("Fixture denial", "NotAllowedError"));
      return true;
    }
    if (action === "lateClosed") return tracks[0].readyState === "ended";
    if (action === "red") {
      if (requests.length < 3) return false;
      const request = requests[2];
      check(request.options.video.width === 32 && request.options.video.height === 16 &&
        request.options.video.frameRate.ideal === 30, "lost size or rate preference");
      request.resolve(stream("red", 64, 32));
      return true;
    }
    if (action === "redClosed") return tracks[1].readyState === "ended";
    if (action === "blue") {
      if (requests.length < 4) return false;
      requests[3].resolve(stream("blue", 96, 48));
      return true;
    }
    if (action === "closed") {
      return requests.length === 4 && tracks.length === 3 && tracks.every(t => t.readyState === "ended");
    }
    throw new Error("Unexpected camera check " + action);
  };
}
