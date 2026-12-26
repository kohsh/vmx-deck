// The web mixer page: a WebSocket to the host's /ws, the C wire client (in
// WebAssembly) behind it, and the DOM drawn from that client's model.

import { AuthState, FINGERPRINT_SIZE, LinkState, SecureState, TOKEN_SIZE, VmxDeckClient } from "./vmxdeck-client.mjs";

const TICK_MS = 25;
const PEAK_PERIOD_MS = 50;
const RECONNECT_MS = [500, 1000, 2000, 4000];

const mixerEl = document.getElementById("mixer");
const linkEl = document.getElementById("link");
const noticeEl = document.getElementById("notice");
const pairEl = document.getElementById("pair");
const pairFormEl = document.getElementById("pair-form");
const pairCodeEl = document.getElementById("pair-code");
const pairErrorEl = document.getElementById("pair-error");
const pairNameEl = document.getElementById("pair-name");

/** Where this browser keeps its token from pairing with this host. */
const TOKEN_KEY = "vmxdeck.token";
/** Where it keeps the host key's fingerprint (hex), to refuse any other. */
const HOST_KEY_KEY = "vmxdeck.hostKey";

const now = () => performance.now();

let client;
let socket = null;
let reconnects = 0;
let drawnRevision = -1;
let peakEpoch = -1;
/** A pairing code waiting for an open socket (from the form or the link). */
let pendingCode = null;
/** The host key fingerprint a pairing link named (hex), until it pairs. */
let linkHostKey = null;
/** The host's key was not the pinned one: stop until a new pairing link. */
let wrongHost = false;
/** This connection has asked the host to list it for approval. */
let requested = false;
/** The last request was a pairing, so a refusal means a wrong code. */
let pairing = false;
/** Faders being dragged: "d:<handle>" / "s:<handle>" -> true. */
const dragging = new Set();
/** Channel rows by key, so redraws keep the DOM (and the fader under a finger). */
const rows = new Map();
/** Device sections by device handle, kept for the same reason. */
const sections = new Map();

function showNotice(text) {
  noticeEl.textContent = text;
  noticeEl.hidden = !text;
}

/* ---- Connection ---- */

function connect() {
  const scheme = location.protocol === "https:" ? "wss" : "ws";
  socket = new WebSocket(`${scheme}://${location.host}/ws`);
  socket.binaryType = "arraybuffer";
  socket.onopen = () => {
    reconnects = 0;
    requested = false;
    const pinned = linkHostKey ?? load(HOST_KEY_KEY);
    client.startSecure(pinned ? fromHex(pinned) : null);
    const token = loadToken();
    if (pendingCode !== null) sendPair();
    else if (token) client.authenticate(token, now());
    else client.linkUp(now());
    flush();
  };
  socket.onmessage = (event) => {
    if (event.data instanceof ArrayBuffer) {
      client.feed(new Uint8Array(event.data), now());
      flush();
      checkSecure();
    }
  };
  socket.onclose = () => {
    socket = null;
    client.linkDown(now());
    if (wrongHost) return; // Only a new pairing link helps.
    const delay = RECONNECT_MS[Math.min(reconnects++, RECONNECT_MS.length - 1)];
    setTimeout(connect, delay);
  };
}

const WRONG_HOST_TEXT =
  "This isn't the VMX Deck this browser paired with: its key has changed. " +
  "If you reinstalled VMX Deck, scan a new pairing code from it.";

/** Closes a link whose encryption failed; a wrong host key stops for good. */
function checkSecure() {
  const state = client.secureState;
  if (state !== SecureState.failed && state !== SecureState.wrongHost) return;
  if (state === SecureState.wrongHost) {
    wrongHost = true;
    showNotice(WRONG_HOST_TEXT);
  }
  if (socket) socket.close(1000);
}

/* ---- Pairing ---- */

function load(key) {
  try {
    return localStorage.getItem(key);
  } catch {
    return null;
  }
}

function store(key, value) {
  try {
    if (value) localStorage.setItem(key, value);
    else localStorage.removeItem(key);
  } catch {
    // Private browsing: kept until the page closes.
  }
}

const toHex = (bytes) => Array.from(bytes, (b) => b.toString(16).padStart(2, "0")).join("");
const fromHex = (hex) => Uint8Array.from(hex.match(/../g), (h) => parseInt(h, 16));

function loadToken() {
  try {
    const text = localStorage.getItem(TOKEN_KEY);
    if (!text) return null;
    const bytes = Uint8Array.from(atob(text), (c) => c.charCodeAt(0));
    return bytes.length === TOKEN_SIZE ? bytes : null;
  } catch {
    return null;
  }
}

function saveToken(bytes) {
  try {
    if (bytes) localStorage.setItem(TOKEN_KEY, btoa(String.fromCharCode(...bytes)));
    else localStorage.removeItem(TOKEN_KEY);
  } catch {
    // Private browsing: pairing lasts until the page closes.
  }
}

/** A name for this browser in the host's paired devices: "iPhone · Safari". */
function deviceName() {
  const ua = navigator.userAgent;
  const device =
    /iPhone/.test(ua) ? "iPhone" :
    /iPad/.test(ua) || (/Macintosh/.test(ua) && navigator.maxTouchPoints > 1) ? "iPad" :
    /Android/.test(ua) ? "Android" :
    /Mac OS X/.test(ua) ? "Mac" :
    /Windows/.test(ua) ? "Windows" :
    /CrOS/.test(ua) ? "Chromebook" :
    /Linux/.test(ua) ? "Linux" : "Browser";
  const browser =
    /Edg\//.test(ua) ? "Edge" :
    /Firefox\/|FxiOS/.test(ua) ? "Firefox" :
    /Chrome\/|CriOS/.test(ua) ? "Chrome" :
    /Safari\//.test(ua) ? "Safari" : "Browser";
  return `${device} · ${browser}`;
}

pairNameEl.textContent = deviceName();

function sendPair() {
  const code = pendingCode;
  pendingCode = null;
  pairing = true;
  pairErrorEl.hidden = true;
  client.pair(code, deviceName(), now());
  flush();
}

/** Takes a code (and the host key's fingerprint) from a pairing link
 *  (".../#pair=123456&key=<hex>"), then hides it. */
function takeCodeFromLink() {
  const hexLength = FINGERPRINT_SIZE * 2;
  const match = new RegExp(`^#pair=(\\d{6})(?:&key=([0-9a-f]{${hexLength}}))?$`).exec(location.hash);
  if (!match) return;
  pendingCode = Number(match[1]);
  if (match[2]) linkHostKey = match[2];
  history.replaceState(null, "", location.pathname + location.search);
}

pairFormEl.addEventListener("submit", (event) => {
  event.preventDefault();
  const digits = pairCodeEl.value.replace(/\D/g, "");
  if (digits.length !== 6) {
    pairErrorEl.textContent = "Enter the six-digit code VMX Deck shows.";
    pairErrorEl.hidden = false;
    return;
  }
  pendingCode = Number(digits);
  if (socket && socket.readyState === WebSocket.OPEN) sendPair();
});

/** Saves a new token, and shows or hides the pairing form. */
function updatePairing() {
  const issued = client.takeIssuedToken();
  if (issued) {
    saveToken(issued);
    pairCodeEl.value = "";
  }
  const state = client.authState;
  if (state === AuthState.accepted) {
    pairing = false;
    // Paired (or signed in): from now on only this host's key will do.
    if (client.secureState === SecureState.established && (issued || !load(HOST_KEY_KEY))) {
      store(HOST_KEY_KEY, toHex(client.hostKeyFingerprint()));
      linkHostKey = null;
    }
  }
  if (state === AuthState.required) {
    if (pairing) {
      pairErrorEl.textContent = "That code didn't work. Check it, or make a new one in VMX Deck.";
      pairErrorEl.hidden = false;
      pairing = false;
    } else if (loadToken()) {
      saveToken(null); // The host forgot this browser (or never knew it).
    }
  }
  const show = state === AuthState.required && pendingCode === null;
  if (show && !requested && socket && socket.readyState === WebSocket.OPEN) {
    // Listed on the host, so someone there can approve it without a code.
    requested = true;
    client.requestPairing(deviceName());
    flush();
  }
  if (pairEl.hidden === show) {
    pairEl.hidden = !show;
    if (show) pairCodeEl.focus();
  }
}

function flush() {
  const tx = client.takeTx();
  if (tx && socket && socket.readyState === WebSocket.OPEN) socket.send(tx);
}

function tick() {
  client.tick(now());
  if (client.linkState === LinkState.ready && peakEpoch !== client.epoch) {
    peakEpoch = client.epoch;
    client.setPeakPeriod(PEAK_PERIOD_MS);
  }
  flush();
}

/* ---- Drawing ---- */

const LINK_TEXT = {
  [LinkState.disconnected]: ["disconnected", "Disconnected"],
  [LinkState.handshaking]: ["connecting", "Connecting…"],
  [LinkState.syncing]: ["connecting", "Syncing…"],
  [LinkState.ready]: ["ready", "Connected"],
};

function el(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
}

function makeRow(key, isDevice, handle) {
  const row = el("div", "channel");
  const name = el("div", "name");
  const label = el("span");
  const value = el("span", "value");
  name.append(label, value);

  const fader = el("input");
  fader.type = "range";
  fader.min = "0";
  fader.max = "100";
  fader.step = "1";
  const release = () => dragging.delete(key);
  fader.addEventListener("pointerdown", () => dragging.add(key));
  fader.addEventListener("pointerup", release);
  fader.addEventListener("pointercancel", release);
  fader.addEventListener("change", release);
  fader.addEventListener("input", () => {
    const volume = Number(fader.value) / 100;
    client.setVolume(isDevice, handle, volume, now());
    value.textContent = `${fader.value}%`;
    value.classList.remove("loud");
    fader.style.setProperty("--fill", `${fader.value}%`);
    flush();
  });

  const meter = el("div", "meter");
  const bar = el("span");
  meter.append(bar);

  const mute = el("button", "mute", "Mute");
  mute.type = "button";
  mute.addEventListener("click", () => {
    const pressed = mute.getAttribute("aria-pressed") === "true";
    client.setMute(isDevice, handle, !pressed);
    flush();
  });

  row.append(name, fader, meter, mute);
  return { row, label, value, fader, bar, mute };
}

function updateRow(r, key, channel, isMaster) {
  r.row.classList.toggle("master", isMaster);
  r.row.classList.toggle("muted", channel.muted);
  const locked = channel.controllable === false;
  r.row.classList.toggle("locked", locked);
  // The device's name heads its card; its own row is its master volume.
  r.label.textContent = isMaster ? "Volume" : channel.name || "App";
  r.fader.disabled = locked;
  r.mute.disabled = locked;
  r.mute.setAttribute("aria-pressed", String(channel.muted));
  r.mute.textContent = channel.muted ? "Muted" : "Mute";
  r.fader.setAttribute("aria-label", `${channel.name || "App"} volume`);
  if (!dragging.has(key)) {
    const percent = Math.round(channel.volume * 100);
    // The fader ends at 100 %; the number shows what the host really has.
    const shown = Math.min(percent, 100);
    r.fader.value = String(shown);
    r.value.textContent = `${percent}%`;
    r.value.classList.toggle("loud", percent > 100 && !channel.muted);
    r.fader.style.setProperty("--fill", `${shown}%`);
  }
}

function draw() {
  updatePairing();
  const state =
    client.authState === AuthState.required
      ? ["disconnected", "Not paired"]
      : LINK_TEXT[client.linkState] ?? LINK_TEXT[LinkState.disconnected];
  linkEl.dataset.state = state[0];
  linkEl.textContent = state[1];

  const revision = client.revision;
  if (revision !== drawnRevision) {
    drawnRevision = revision;
    drawMixer();
  }
  drawPeaks();
  requestAnimationFrame(draw);
}

function drawMixer() {
  const devices = client.devices();
  const sessions = client.sessions();
  const seenRows = new Set();
  const seenSections = new Set();
  const order = [];

  for (const device of devices) {
    let sec = sections.get(device.handle);
    if (!sec) {
      sec = { section: el("section", "device"), heading: el("h2") };
      sections.set(device.handle, sec);
    }
    seenSections.add(device.handle);
    sec.heading.replaceChildren(device.name || "Device");
    if (device.isDefault) sec.heading.append(el("span", "badge", "Default"));

    const channels = [{ isDevice: true, channel: device }];
    for (const s of sessions) if (s.device === device.handle) channels.push({ isDevice: false, channel: s });

    const children = [sec.heading];
    for (const { isDevice, channel } of channels) {
      const key = `${isDevice ? "d" : "s"}:${channel.handle}`;
      seenRows.add(key);
      let r = rows.get(key);
      if (!r) {
        r = makeRow(key, isDevice, channel.handle);
        rows.set(key, r);
      }
      updateRow(r, key, channel, isDevice);
      children.push(r.row);
    }
    placeChildren(sec.section, children);
    order.push(sec.section);
  }
  for (const key of rows.keys()) if (!seenRows.has(key)) { rows.delete(key); dragging.delete(key); }
  for (const handle of sections.keys()) if (!seenSections.has(handle)) sections.delete(handle);

  placeChildren(mixerEl, order);
  if (wrongHost) showNotice(WRONG_HOST_TEXT);
  else if (client.linkState === LinkState.ready && devices.length === 0) showNotice("The host has no audio devices.");
  else showNotice("");
}

/**
 * Makes `parent`'s children exactly `children`, in order, moving a node only
 * when it is out of place. A node taken out of the page, even briefly, loses
 * the pointer: a fader under a finger would stop following it mid-drag.
 */
function placeChildren(parent, children) {
  children.forEach((child, i) => {
    const current = parent.children[i] ?? null;
    if (current !== child) parent.insertBefore(child, current);
  });
  while (parent.children.length > children.length) parent.lastElementChild.remove();
}

function drawPeaks() {
  const devices = client.devices();
  const sessions = client.sessions();
  for (const d of devices) setPeak(`d:${d.handle}`, d.peak);
  for (const s of sessions) setPeak(`s:${s.handle}`, s.peak);
}

function setPeak(key, peak) {
  const r = rows.get(key);
  if (!r) return;
  const level = Math.max(0, Math.min(1, peak));
  r.bar.style.setProperty("--scale", level > 0 ? String(level) : "1");
  r.bar.style.transform = `scaleX(${level})`;
}

/* ---- Start ---- */

async function main() {
  try {
    client = await VmxDeckClient.load("vmxdeck_web_client.wasm");
  } catch (error) {
    linkEl.dataset.state = "disconnected";
    linkEl.textContent = "Unavailable";
    showNotice(
      "This host was built without the web client module. Build the web " +
        "preset (python3 vmxdeck.py --run web-test), then rebuild the server.",
    );
    console.error(error);
    return;
  }
  takeCodeFromLink();
  connect();
  setInterval(tick, TICK_MS);
  requestAnimationFrame(draw);
}

main();
