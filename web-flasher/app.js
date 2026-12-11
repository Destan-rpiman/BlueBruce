import { ESPLoader, Transport } from "./vendor/esptool-js.js";

const PARTS = [
  {
    name: "bootloader.bin",
    offset: 0x0000,
    url: "./firmware/m5stack-sticks3/bootloader.bin",
  },
  {
    name: "partitions.bin",
    offset: 0x8000,
    url: "./firmware/m5stack-sticks3/partitions.bin",
  },
  {
    name: "firmware.bin",
    offset: 0x10000,
    url: "./firmware/m5stack-sticks3/firmware.bin",
  },
];

const flashButton = document.querySelector("#flash-button");
const flashButtonLabel = flashButton?.querySelector(".button-label");
const retryButton = document.querySelector("#retry-button");
const statusElement = document.querySelector("#status");
const progressElement = document.querySelector("#flash-progress");
const progressLabel = document.querySelector("#progress-label");
const logElement = document.querySelector("#flash-log");
const firmwareVersion = document.querySelector("#firmware-version");
const firmwareSize = document.querySelector("#firmware-size");
const browserStatus = document.querySelector("#browser-status");
const chipStatus = document.querySelector("#chip-status");
const firmwareFiles = document.querySelector("#firmware-files");

let loadedParts = [];
let flashing = false;

function setStatus(message) {
  if (statusElement) statusElement.textContent = message;
}

function setButtonLabel(message) {
  if (flashButtonLabel) flashButtonLabel.textContent = message;
}

function setProgress(value) {
  const safeValue = Math.max(0, Math.min(100, Math.round(value)));
  if (progressElement) progressElement.value = safeValue;
  if (progressLabel) progressLabel.textContent = `${safeValue}%`;
}

function clearLog() {
  if (logElement) logElement.textContent = "";
}

function log(message) {
  if (!logElement) return;
  logElement.textContent += `${String(message).trimEnd()}\n`;
  logElement.scrollTop = logElement.scrollHeight;
}

function formatBytes(bytes) {
  if (bytes < 1024) return `${bytes} B`;
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`;
  return `${(bytes / (1024 * 1024)).toFixed(2)} MB`;
}

function formatOffset(offset) {
  return `0x${offset.toString(16).toUpperCase().padStart(4, "0")}`;
}

function renderParts() {
  if (!firmwareFiles) return;
  firmwareFiles.innerHTML = PARTS.map((part, index) => {
    const loaded = loadedParts[index];
    const state = loaded ? `Ready · ${formatBytes(loaded.data.byteLength)}` : "Loading";
    return `<tr>
      <td><span class="file-icon">◆</span><a href="${part.url}" download>${part.name}</a></td>
      <td>${formatOffset(part.offset)}</td>
      <td><span class="file-state">${state}</span></td>
    </tr>`;
  }).join("");
}

async function loadFirmware() {
  loadedParts = [];
  renderParts();
  setStatus("Loading firmware package…");
  setButtonLabel("Loading firmware…");
  if (flashButton) flashButton.disabled = true;
  if (retryButton) retryButton.hidden = true;

  try {
    for (const part of PARTS) {
      const response = await fetch(part.url, { cache: "no-cache" });
      if (!response.ok) throw new Error(`${part.name} returned HTTP ${response.status}`);
      loadedParts.push({ ...part, data: new Uint8Array(await response.arrayBuffer()) });
      renderParts();
    }

    const totalSize = loadedParts.reduce((sum, part) => sum + part.data.byteLength, 0);
    if (firmwareSize) firmwareSize.textContent = formatBytes(totalSize);
    if (firmwareVersion) firmwareVersion.textContent = "M5StickS3 build";
    if (!updateBrowserStatus()) {
      setStatus("Use desktop Chrome or Edge to access Web Serial.");
      setButtonLabel("Browser not supported");
      if (flashButton) flashButton.disabled = true;
    } else {
      setStatus("Ready. Connect your board, then click Flash.");
      setButtonLabel("Flash BlueBruce");
      if (flashButton) flashButton.disabled = false;
    }
  } catch (error) {
    const message = error instanceof Error ? error.message : String(error);
    setStatus(`Could not load firmware: ${message}`);
    setButtonLabel("Firmware unavailable");
    if (retryButton) retryButton.hidden = false;
    log(`Firmware load failed: ${message}`);
  }
}

function updateBrowserStatus() {
  const supported = "serial" in navigator;
  if (browserStatus) browserStatus.textContent = supported ? "Web Serial ready" : "Chrome / Edge required";
  if (!supported) {
    setStatus("Use desktop Chrome or Edge to access Web Serial.");
    setButtonLabel("Browser not supported");
  }
  return supported;
}

async function flashFirmware() {
  if (flashing || loadedParts.length !== PARTS.length) return;
  if (!updateBrowserStatus()) return;

  flashing = true;
  flashButton.disabled = true;
  if (retryButton) retryButton.hidden = true;
  clearLog();
  setProgress(0);
  setStatus("Choose your M5StickS3 serial port…");
  setButtonLabel("Choose serial port…");

  let transport;
  try {
    const port = await navigator.serial.requestPort();
    transport = new Transport(port, true);
    const terminal = {
      clean: clearLog,
      writeLine: log,
      write: (message) => log(message),
    };
    const loader = new ESPLoader({
      transport,
      baudrate: 460800,
      terminal,
      debugLogging: false,
      serialOptions: { bufferSize: 65536 },
    });

    setStatus("Connecting to ESP32-S3…");
    setButtonLabel("Connecting…");
    const reportedChip = await loader.main();
    const chipName = String(reportedChip || loader.chip?.CHIP_NAME || "ESP32-S3");
    if (!chipName.toUpperCase().includes("ESP32-S3")) {
      throw new Error(`Detected ${chipName}. This flasher is for ESP32-S3 only.`);
    }
    if (chipStatus) chipStatus.textContent = chipName;
    log(`Connected: ${chipName}`);

    setStatus("Writing bootloader, partitions, and firmware…");
    setButtonLabel("Flashing…");
    await loader.writeFlash({
      fileArray: loadedParts.map((part) => ({ data: part.data, address: part.offset })),
      flashMode: "keep",
      flashFreq: "keep",
      flashSize: "8MB",
      eraseAll: false,
      compress: true,
      reportProgress: (fileIndex, written, total) => {
        const completedBefore = loadedParts.slice(0, fileIndex).reduce((sum, part) => sum + part.data.byteLength, 0);
        const percent = ((completedBefore + written) / loadedParts.reduce((sum, part) => sum + part.data.byteLength, 0)) * 100;
        setProgress(percent);
        setStatus(`Flashing ${loadedParts[fileIndex]?.name ?? "firmware"}…`);
      },
    });

    setProgress(100);
    await loader.after("hard_reset");
    setStatus("Flash complete. Your M5StickS3 is restarting.");
    setButtonLabel("Flash complete");
    log("Verified and restarted successfully.");
  } catch (error) {
    const message = error instanceof Error ? error.message : String(error);
    setStatus(`Flash failed: ${message}`);
    setButtonLabel("Try again");
    log(`Flash failed: ${message}`);
  } finally {
    try {
      if (transport) await transport.disconnect();
    } catch (error) {
      log(`Disconnect notice: ${error instanceof Error ? error.message : String(error)}`);
    }
    flashing = false;
    if (flashButton && loadedParts.length === PARTS.length) flashButton.disabled = false;
  }
}

flashButton?.addEventListener("click", flashFirmware);
retryButton?.addEventListener("click", loadFirmware);

updateBrowserStatus();
renderParts();
loadFirmware();
