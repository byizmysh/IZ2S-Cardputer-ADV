import { ESPLoader, Transport } from "./esptool-js.js";
import { buildKeysBlob } from "./keys.mjs";
import { displayError, initLanguage, setMessage, translate } from "./language.mjs";

initLanguage();

const $ = id => document.getElementById(id);
const els = {
  version: $("version"),
  doneVersion: $("done-version"),
  warning: $("browser-warning"),
  connectCard: $("step-connect"),
  installCard: $("step-install"),
  doneCard: $("step-done"),
  doneTitle: $("done-title"),
  connect: $("connect-btn"),
  install: $("install-btn"),
  restart: $("restart-btn"),
  deviceInfo: $("device-info"),
  deviceName: $("device-name"),
  deviceMac: $("device-mac"),
  deviceLayout: $("device-layout"),
  devicePayload: $("device-payload"),
  deviceKeys: $("device-keys"),
  keysFile: $("keys-file"),
  keysStatus: $("keys-status"),
  connectStatus: $("connect-status"),
  installStatus: $("install-status"),
  payloadNote: $("payload-note"),
  warningBox: $("warning-box"),
  warningTitle: $("warning-title"),
  warningText: $("warning-text"),
  eraseConfirm: $("erase-confirm"),
  confirmText: $("confirm-text"),
  doneLayout: $("done-layout"),
  progress: $("progress"),
  progressBar: $("progress-bar"),
  progressText: $("progress-text"),
  progressStep: $("progress-step"),
  log: $("log"),
};

const state = {
  meta: null,
  port: null,
  transport: null,
  loader: null,
  keysBlob: null,
  keysName: "",
  connected: false,
  layoutKey: null,
  layout: null,
  firmware: null,
  payload: null,
  busy: false,
};

const supportsSerial = "serial" in navigator;
els.connect.disabled = true;
if (!supportsSerial) {
  els.warning.classList.remove("hidden");
  setMessage(els.connect, "serialUnavailable");
}

function log(text, append = false) {
  if (text == null) return;
  if (append) {
    els.log.textContent += String(text);
  } else {
    els.log.textContent += String(text) + "\n";
  }
  if (els.log.textContent.length > 24000) {
    els.log.textContent = els.log.textContent.slice(-18000);
  }
  els.log.scrollTop = els.log.scrollHeight;
}

const terminal = {
  clean() { els.log.textContent = ""; },
  writeLine(text) { log(text); },
  write(text) { log(text, true); },
};

function setStatus(element, key, kind = "", values) {
  setMessage(element, key, values);
  element.classList.toggle("error", kind === "error");
  element.classList.toggle("ok", kind === "ok");
}

function setProgress(percent, label, part) {
  const value = Math.max(0, Math.min(100, Math.round(percent)));
  els.progress.setAttribute("aria-valuenow", value);
  els.progressBar.style.width = value + "%";
  els.progressText.textContent = value + "%";
  setMessage(els.progressStep, label, part && { part: () => translate(part) });
}

function readU32(bytes, offset) {
  return (bytes[offset] | (bytes[offset + 1] << 8) |
          (bytes[offset + 2] << 16) | (bytes[offset + 3] << 24)) >>> 0;
}

function parsePartitions(bytes) {
  const parts = [];
  for (let offset = 0; offset + 32 <= bytes.length; offset += 32) {
    if (bytes[offset] !== 0xaa || bytes[offset + 1] !== 0x50) continue;
    if (bytes[offset + 2] === 0xeb && bytes[offset + 3] === 0xeb) break;
    let label = "";
    for (let i = 0; i < 16; ++i) {
      const value = bytes[offset + 12 + i];
      if (!value) break;
      label += String.fromCharCode(value);
    }
    parts.push({
      type: bytes[offset + 2],
      subtype: bytes[offset + 3],
      offset: readU32(bytes, offset + 4),
      size: readU32(bytes, offset + 8),
      label,
    });
  }
  return parts;
}

function containsBytes(haystack, marker) {
  outer: for (let i = 0; i + marker.length <= haystack.length; ++i) {
    for (let j = 0; j < marker.length; ++j) {
      if (haystack[i + j] !== marker[j]) continue outer;
    }
    return true;
  }
  return false;
}

const M5_MARKERS = ["LauncherWifiKey!", "bmorcelli", "launcherhub.net"].map(text =>
  Uint8Array.from(text, character => character.charCodeAt(0)));

function toBinaryString(bytes) {
  let result = "";
  const chunk = 0x8000;
  for (let offset = 0; offset < bytes.length; offset += chunk) {
    result += String.fromCharCode.apply(null, bytes.subarray(offset, Math.min(offset + chunk, bytes.length)));
  }
  return result;
}

function equalBytes(left, right) {
  if (left.length !== right.length) return false;
  for (let i = 0; i < left.length; ++i) if (left[i] !== right[i]) return false;
  return true;
}

async function sha256Hex(bytes) {
  const digest = await crypto.subtle.digest("SHA-256", bytes);
  return Array.from(new Uint8Array(digest), value => value.toString(16).padStart(2, "0")).join("");
}

function updateInstallReady() {
  els.install.disabled = !(state.connected && state.layoutKey && state.keysBlob &&
    els.eraseConfirm.checked && !state.busy);
}

function showDeviceKeys(key, values) {
  setMessage(els.deviceKeys, key, values);
  if (!key) els.deviceKeys.textContent = "—";
}

function showKeyError(error) {
  const missing = /^prod\.keys is missing: (.+)$/.exec(error.message);
  const invalid = /^Key (.+) must be 32 hexadecimal characters\.$/.exec(error.message);
  if (missing) {
    setStatus(els.keysStatus, "keysMissing", "error", { fields: missing[1] });
  } else if (invalid) {
    setStatus(els.keysStatus, "keysFormat", "error", { field: invalid[1] });
  } else {
    setStatus(els.keysStatus, "keysError", "error");
  }
}

async function loadKeysFile() {
  const file = els.keysFile.files && els.keysFile.files[0];
  state.keysBlob = null;
  state.keysName = "";
  if (!file) {
    setStatus(els.keysStatus, "keysRequired");
    showDeviceKeys(state.connected ? "keysRequired" : null);
    updateInstallReady();
    return;
  }
  try {
    const requirements = (state.meta && state.meta.requirements) || {};
    const blob = buildKeysBlob(await file.text(), {
      fields: requirements.keysFields,
      blobBytes: requirements.keysBlobBytes,
      version: requirements.keysVersion,
    });
    state.keysBlob = blob;
    state.keysName = file.name;
    setStatus(els.keysStatus, "keysLoaded", "ok", { filename: file.name });
    log(`prod.keys loaded: ${file.name} (76-byte CIVK record ready; values not logged)`);
    if (state.connected) showDeviceKeys("keysFrom", { filename: file.name });
  } catch (error) {
    showKeyError(error);
    log(`prod.keys rejected: ${error.message || error}`);
    showDeviceKeys(state.connected ? "keysInvalid" : null);
  }
  updateInstallReady();
}

async function fetchBytes(url) {
  const response = await fetch(url, { cache: "no-store" });
  if (!response.ok) throw new Error(`Cannot read ${url}: HTTP ${response.status}`);
  return new Uint8Array(await response.arrayBuffer());
}

async function closePort() {
  try { if (state.transport) await state.transport.disconnect(); } catch (error) { /* already gone */ }
  try { if (state.port) await state.port.close(); } catch (error) { /* already gone */ }
  state.transport = null;
  state.port = null;
  state.loader = null;
  state.connected = false;
}

async function detectM5Launcher(parts) {
  const candidates = parts.filter(part => part.type === 0 &&
    (part.label === "app0" || part.subtype === 0x20));
  for (const part of candidates) {
    const length = Math.min(part.size, 0x2b000);
    if (!length) continue;
    const data = await state.loader.readFlash(part.offset, length);
    if (M5_MARKERS.some(marker => containsBytes(data, marker))) return part;
  }
  return null;
}

function selectLayout(m5Part) {
  if (m5Part && (m5Part.offset !== 0x10000 || m5Part.size !== 0x150000 || m5Part.subtype !== 0x20)) {
    throw displayError("wrongLayout", null,
      `Unexpected M5Launcher partition at 0x${m5Part.offset.toString(16)}, size 0x${m5Part.size.toString(16)}.`);
  }
  state.layoutKey = m5Part ? "m5launcher" : "clean";
  state.layout = state.meta.layouts[state.layoutKey];
  const variant = m5Part ? "M5" : "Clean";
  setMessage(els.deviceLayout, "layout" + variant);
  setMessage(els.devicePayload, "targetValues", {
    app: "0x" + state.layout.appOffset.toString(16),
    payload: "0x" + state.layout.payloadOffset.toString(16),
    keys: "0x" + state.layout.keysOffset.toString(16),
  });
  setMessage(els.payloadNote, "note" + variant);
  setMessage(els.warningTitle, "erase" + variant);
  setMessage(els.warningText, "warning" + variant);
  setMessage(els.confirmText, "confirm" + variant);
  setMessage(els.doneLayout, "done" + variant);
  els.warningBox.classList.remove("hidden");
  els.eraseConfirm.checked = false;
}

function showDisconnectedView() {
  els.deviceInfo.classList.add("hidden");
  els.warningBox.classList.add("hidden");
  els.installCard.classList.add("locked");
  setMessage(els.payloadNote, "layoutPending");
}

async function connect() {
  if (!supportsSerial || state.busy) return;
  state.busy = true;
  state.connected = false;
  state.layoutKey = null;
  state.layout = null;
  els.connect.disabled = true;
  showDisconnectedView();
  els.eraseConfirm.checked = false;
  updateInstallReady();
  setStatus(els.connectStatus, "portPrompt");
  log("Requesting serial port");
  try {
    state.port = await navigator.serial.requestPort();
    state.transport = new Transport(state.port, false);
    state.loader = new ESPLoader({
      transport: state.transport,
      baudrate: 921600,
      romBaudrate: 115200,
      // Chrome's default 255-byte Web Serial buffer drops bytes during large
      // high-baud readbacks (for example the 2 MiB payload verification).
      serialOptions: { bufferSize: 65536 },
      terminal,
    });
    setStatus(els.connectStatus, "connecting");
    const chip = await state.loader.main();
    if (!/ESP32-S3/i.test(chip)) throw displayError("wrongChip", { chip });
    const mac = await state.loader.chip.readMac(state.loader);
    log(`Connected: ${chip} (${mac})`);

    setStatus(els.connectStatus, "readPartitions");
    const table = await state.loader.readFlash(
      state.meta.requirements.partitionTableAddress,
      state.meta.requirements.partitionTableSize,
    );
    const parts = parsePartitions(table);
    log(`Partition entries found: ${parts.length}`);
    const m5Part = await detectM5Launcher(parts);
    if (m5Part) {
      log(`M5Launcher detected at 0x${m5Part.offset.toString(16)} (${m5Part.size} B)`);
    } else {
      log("M5Launcher not found; clean 8 MiB layout will be used");
    }
    selectLayout(m5Part);
    state.connected = true;
    log(`Selected layout: ${state.layoutKey}; app @ 0x${state.layout.appOffset.toString(16)}, ` +
        `payload @ 0x${state.layout.payloadOffset.toString(16)}, keys @ 0x${state.layout.keysOffset.toString(16)}`);

    els.deviceInfo.classList.remove("hidden");
    els.deviceName.textContent = `${chip} · ${state.meta.board}`;
    els.deviceMac.textContent = mac;
    showDeviceKeys(state.keysBlob ? "keysFrom" : "keysRequired", { filename: state.keysName });
    els.installCard.classList.remove("locked");
    els.connect.disabled = true;
    setMessage(els.connect, "connected");
    setStatus(els.connectStatus, "connectSuccess", "ok");
  } catch (error) {
    log(`Connection failed: ${error.message || error}`);
    setStatus(els.connectStatus, error.uiKey || "connectFailed", "error", error.uiValues);
    await closePort();
    state.layoutKey = null;
    state.layout = null;
    els.connect.disabled = !supportsSerial;
    setMessage(els.connect, "connect");
  } finally {
    state.busy = false;
    updateInstallReady();
  }
}

async function install() {
  if (!state.loader || !state.layout || !state.keysBlob || !state.connected ||
      !els.eraseConfirm.checked || state.busy) return;
  state.busy = true;
  els.install.disabled = true;
  els.connect.disabled = true;
  setProgress(0, "preparing");
  setStatus(els.installStatus, "readImages");
  try {
    const layout = state.layout;
    if (!state.firmware) state.firmware = await fetchBytes("/firmware.bin");
    if (!state.payload) state.payload = await fetchBytes("/payload.bin");
    const partitionTable = await fetchBytes(layout.partitionTable);
    const bootloader = layout.writeBootloader ? await fetchBytes("/bootloader.bin") : null;

    if (state.firmware.length !== state.meta.app.size ||
        await sha256Hex(state.firmware) !== state.meta.app.sha256) {
      throw new Error("Embedded firmware identity check failed.");
    }
    if (state.firmware.length > layout.appSize) {
      throw new Error("Firmware does not fit the selected application slot.");
    }
    if (state.payload.length !== state.meta.payload.size ||
        await sha256Hex(state.payload) !== state.meta.payload.sha256) {
      throw new Error("Embedded payload identity check failed.");
    }
    const partitionTableHash = await sha256Hex(partitionTable);
    if (partitionTable.length !== layout.partitionTableSize ||
        partitionTableHash !== layout.partitionTableSHA256) {
      throw new Error(
        `Embedded partition table identity check failed (got ${partitionTable.length} bytes ${partitionTableHash}; ` +
        `expected ${layout.partitionTableSize} bytes ${layout.partitionTableSHA256}).`,
      );
    }
    if (layout.writeBootloader) {
      const bootloaderHash = await sha256Hex(bootloader);
      if (bootloader.length !== state.meta.bootloader.size ||
          bootloaderHash !== state.meta.bootloader.sha256) {
        throw new Error(
          `Embedded bootloader identity check failed (got ${bootloader.length} bytes ${bootloaderHash}; ` +
          `expected ${state.meta.bootloader.size} bytes ${state.meta.bootloader.sha256}).`,
        );
      }
    }

    const keysBlob = state.keysBlob;
    const files = [];
    if (layout.writeBootloader) {
      files.push({
        label: "bootloader",
        uiKey: "bootloader",
        data: toBinaryString(bootloader),
        address: layout.bootloaderOffset ?? 0,
        bytes: bootloader.length,
        source: bootloader,
        verify: "sha256",
        hash: state.meta.bootloader.sha256,
      });
    }
    files.push(
      {
        label: "partition table",
        uiKey: "partitionTable",
        data: toBinaryString(partitionTable),
        address: state.meta.requirements.partitionTableAddress,
        bytes: partitionTable.length,
        source: partitionTable,
        verify: "sha256",
        hash: layout.partitionTableSHA256,
      },
      {
        label: "firmware",
        uiKey: "firmware",
        data: toBinaryString(state.firmware),
        address: layout.appOffset,
        bytes: state.firmware.length,
        source: state.firmware,
        verify: "sha256",
        hash: state.meta.app.sha256,
      },
      {
        label: "payload",
        uiKey: "payload",
        data: toBinaryString(state.payload),
        address: layout.payloadOffset,
        bytes: state.payload.length,
        source: state.payload,
        verify: "sha256",
        hash: state.meta.payload.sha256,
      },
      {
        label: "keys",
        uiKey: "keys",
        data: toBinaryString(keysBlob),
        address: layout.keysOffset,
        bytes: keysBlob.length,
        source: keysBlob,
        verify: "bytes",
        hash: "",
      },
    );

    const totalBytes = files.reduce((sum, file) => sum + file.bytes, 0);
    const before = [];
    let cumulative = 0;
    for (const file of files) {
      before.push(cumulative);
      cumulative += file.bytes;
    }

    setStatus(els.installStatus, "writingLayout");
    log(`Full install (${state.layoutKey}): writing ${files.map(f => `${f.label}=${f.bytes}@0x${f.address.toString(16)}`).join(", ")}`);
    await state.loader.writeFlash({
      fileArray: files.map(file => ({ data: file.data, address: file.address })),
      flashSize: "keep",
      flashMode: "keep",
      flashFreq: "keep",
      eraseAll: false,
      compress: true,
      reportProgress: (fileIndex, written, total) => {
        if (!total) return;
        const fraction = Math.max(0, Math.min(1, written / total));
        const done = (before[fileIndex] + files[fileIndex].bytes * fraction) / totalBytes;
        setProgress(done * 88, "writingPart", files[fileIndex].uiKey);
      },
    });

    setStatus(els.installStatus, "verifying");
    for (let index = 0; index < files.length; ++index) {
      const file = files[index];
      const percent = 88 + ((index + 1) / files.length) * 11;
      setProgress(percent, "verifyingPart", file.uiKey);
      const readback = await state.loader.readFlash(file.address, file.bytes);
      if (file.verify === "bytes") {
        if (!equalBytes(readback, file.source)) throw new Error(`${file.label} verification failed.`);
      } else if (await sha256Hex(readback) !== file.hash) {
        throw new Error(`${file.label} verification failed.`);
      }
      log(`${file.label} readback verified`);
    }

    setProgress(100, "done");
    setStatus(els.installStatus, "installed", "ok");
    log("Resetting the ADV");
    await state.loader.after("hard_reset");
    await closePort();
    els.connectCard.classList.add("hidden");
    els.installCard.classList.add("hidden");
    els.doneCard.classList.remove("hidden");
    els.doneTitle.focus();
  } catch (error) {
    log(`Install failed: ${error.message || error}`);
    setStatus(els.installStatus, "installFailed", "error");
    setProgress(0, "failed");
    try { if (state.loader) await state.loader.after("hard_reset"); } catch (resetError) { /* ignore */ }
    await closePort();
    updateInstallReady();
    els.install.disabled = true;
    showDisconnectedView();
    els.connect.disabled = !supportsSerial;
    setMessage(els.connect, "connect");
  } finally {
    state.busy = false;
    updateInstallReady();
  }
}

async function boot() {
  try {
    const response = await fetch("/api/meta", { cache: "no-store" });
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    state.meta = await response.json();
    els.version.textContent = state.meta.version;
    els.doneVersion.textContent = state.meta.version;
    log(`IZ2S ADV Loader ${state.meta.version}`);
    log(`Firmware ${state.meta.app.size} bytes · ${state.meta.app.sha256}`);
    log(`Payload  ${state.meta.payload.size} bytes · ${state.meta.payload.sha256}`);
    log(`Bootloader ${state.meta.bootloader.size} bytes · ${state.meta.bootloader.sha256}`);
    log(`Layouts: m5launcher app=0x${state.meta.layouts.m5launcher.appOffset.toString(16)}, ` +
        `clean app=0x${state.meta.layouts.clean.appOffset.toString(16)}`);
    els.connect.disabled = !supportsSerial;
  } catch (error) {
    log(`Could not load installer metadata: ${error.message || error}`);
    setStatus(els.connectStatus, "metadataError", "error");
    els.connect.disabled = true;
    return;
  }
}

els.connect.addEventListener("click", connect);
els.install.addEventListener("click", install);
els.keysFile.addEventListener("change", loadKeysFile);
els.eraseConfirm.addEventListener("change", updateInstallReady);
els.restart.addEventListener("click", () => window.location.reload());
window.addEventListener("beforeunload", () => {
  if (state.port) state.port.close().catch(() => {});
});

if (supportsSerial) {
  navigator.serial.addEventListener("disconnect", event => {
    if (state.port && event.target === state.port) {
      log("ADV disconnected");
      state.port = null;
      state.transport = null;
      state.loader = null;
      state.connected = false;
      state.layoutKey = null;
      state.layout = null;
      updateInstallReady();
      els.connect.disabled = !supportsSerial;
      setMessage(els.connect, "connect");
      els.install.disabled = true;
      showDisconnectedView();
      setStatus(els.connectStatus, "disconnected", "error");
    }
  });
}

boot();
