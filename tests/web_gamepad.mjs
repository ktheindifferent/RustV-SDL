// SPDX-License-Identifier: Zlib
// Drive the real Emscripten event, polling and vibration paths without hardware.
export function installGamepadFixture() {
  let pad, actuator;
  const calls = [];
  const devices = () => [null, null, pad];
  Object.defineProperty(navigator, "getGamepads", { value: devices });
  const event = name => {
    const message = new Event(name);
    Object.defineProperty(message, "gamepad", { value: pad });
    window.dispatchEvent(message);
  };
  function button(index, value) {
    pad.buttons[index] = { value, pressed: value > 0.5, touched: value > 0 };
  }
  function connect(size, effects, standard = true) {
    actuator = {
      effects,
      playEffect(type, parameters) {
        calls.push([type, parameters]);
        return Promise.resolve("complete");
      },
    };
    pad = {
      id: "Browser fixture (STANDARD GAMEPAD Vendor: 045e Product: 0b13)",
      timestamp: 1, index: 2, connected: true, axes: [0.5, 0, -0.25, 0],
      mapping: standard ? "standard" : "",
      buttons: Array(size), vibrationActuator: actuator,
    };
    for (let i = 0; i < size; ++i) button(i, 0);
    for (const i of [0, 8, 12, 15, size - 1]) button(i, 1);
    button(6, 0.75);
    button(7, 0.25);
  }
  connect(26, ["dual-rumble", "trigger-rumble"]);
  let rejected = false;
  window.padTest = action => {
    if (action === "ready") return navigator.getGamepads === devices;
    if (action === "change") {
      ++pad.timestamp;
      pad.axes[0] = -0.5;
      for (const i of [0, 8, 12, 15, pad.buttons.length - 1]) button(i, 0);
      for (const i of [1, 9, 13, 14]) button(i, 1);
      button(6, 0);
      button(7, 1);
    } else if (action === "effects") {
      const expected = [
        ["dual-rumble", 65535, 1, 0, 0],
        ["trigger-rumble", 65535, 1, 2, 32768],
        ["trigger-rumble", 7, 11, 2, 32768],
        ["trigger-rumble", 7, 11, 0, 0],
        ["dual-rumble", 0, 0, 0, 0],
      ];
      const fields = ["strongMagnitude", "weakMagnitude", "leftTrigger", "rightTrigger"];
      return calls.length === expected.length && calls.every(([type, parameters], i) =>
        type === expected[i][0] && parameters.duration === 3000 && !parameters.startDelay &&
        fields.every((field, j) => parameters[field] === expected[i][j + 1] / 65535));
    } else if (action === "throw") {
      pad.vibrationActuator = { playEffect() { throw new DOMException("No device"); } };
    } else if (action === "restore") {
      pad.vibrationActuator = actuator;
    } else if (action === "missing") {
      pad.vibrationActuator = null;
    } else if (action === "retained") {
      const [type, parameters] = calls.at(-1);
      return type === "trigger-rumble" && !parameters.strongMagnitude &&
        !parameters.weakMagnitude && parameters.leftTrigger === 3 / 65535;
    } else if (action === "reject") {
      pad.vibrationActuator = {
        playEffect() {
          rejected = true;
          return Promise.reject(new DOMException("Hidden tab", "NotAllowedError"));
        },
      };
    } else if (action === "closed") {
      return rejected && !pad;
    } else if (action === "disconnect") {
      pad.connected = false;
      event("gamepaddisconnected");
      pad = null;
    } else {
      if (action === "wide") connect(64, undefined);
      else if (action === "empty") connect(17, []);
      else if (action === "broken") {
        connect(17, ["dual-rumble", "trigger-rumble"]);
        delete actuator.playEffect;
      } else if (action === "raw") {
        connect(64, ["trigger-rumble"], false);
        pad.axes = Array(64).fill(0);
        pad.axes[63] = -1;
        pad.timestamp = 0;
      } else throw new Error(action);
      event("gamepadconnected");
    }
    return true;
  };
}
