import { loadFirmware, flashFirmware, assertSupportedChip } from "./flash-plan.mjs";

const $ = (id) => document.getElementById(id);
const connectButton = $("connectButton");
const flashButton = $("flashButton");
const disconnectButton = $("disconnectButton");
const deviceStatus = $("deviceStatus");
const chipName = $("chipName");
const log = $("log");
const progressBar = $("progressBar");
const progressLabel = $("progressLabel");

let firmware = null;
let loader = null;
let transport = null;
let port = null;
let busy = false;
let unloading = false;
const supported = window.isSecureContext && "serial" in navigator;

function appendLog(message) {
  log.textContent = (log.textContent + String(message).replace(/\x1b\[[0-9;]*[A-Za-z]/g, "")).slice(-40000);
  log.scrollTop = log.scrollHeight;
}

function status(message, kind = "idle") {
  deviceStatus.textContent = message;
  deviceStatus.dataset.state = kind;
}

function updateButtons() {
  connectButton.disabled = !supported || busy || !!loader;
  flashButton.disabled = !supported || busy || !firmware;
  disconnectButton.disabled = busy || !transport;
}

function setBusy(value) {
  busy = value;
  updateButtons();
}

function showError(error) {
  const message = error instanceof Error ? error.message : String(error);
  appendLog("\nError: " + message + "\n");
  status(message, "error");
}

async function releasePort() {
  const currentTransport = transport;
  const currentPort = port;
  loader = null;
  transport = null;
  port = null;
  chipName.textContent = "No device connected";
  try {
    if (currentTransport) await currentTransport.disconnect();
    else if (currentPort?.readable || currentPort?.writable) await currentPort.close();
  } catch (error) {
    appendLog("\nConnection closed: " + error.message + "\n");
  }
  updateButtons();
}

async function connect() {
  // Must run directly from the click, before imports/downloads consume user activation.
  port = await navigator.serial.requestPort();
  status("Connecting to your device...", "busy");
  const { ESPLoader, Transport } = await import("./vendor/esptool-js-0.7.1.mjs");
  transport = new Transport(port);
  loader = new ESPLoader({
    transport,
    baudrate: 115200,
    serialOptions: { bufferSize: 65536 },
    debugLogging: false,
    terminal: {
      clean() {},
      write: appendLog,
      writeLine: (line) => appendLog(line + "\n"),
    },
  });
  const description = await loader.main();
  assertSupportedChip(loader);
  chipName.textContent = description;
  status("Connected. Ready to flash M5StickS3.", "ready");
}

connectButton.addEventListener("click", async () => {
  setBusy(true);
  try {
    await connect();
  } catch (error) {
    await releasePort();
    if (error.name === "NotFoundError") status("No port selected. Click Flash to try again.");
    else showError(error);
  } finally {
    setBusy(false);
  }
});

flashButton.addEventListener("click", async () => {
  if (!firmware || busy) return;
  setBusy(true);
  $("flashProgress").hidden = false;
  progressBar.value = 0;
  progressLabel.textContent = "Preparing...";
  let written = false;
  try {
    if (!loader) await connect();
    status("Flashing. Keep the USB cable connected.", "busy");
    const images = firmware.images;
    const size = images.reduce((sum, image) => sum + image.data.length, 0);
    await flashFirmware(loader, images, (index, transferred, total) => {
      const completed = images.slice(0, index).reduce((sum, image) => sum + image.data.length, 0);
      const fraction = total > 0 ? Math.min(1, transferred / total) : 0;
      const percent = Math.min(99, Math.floor(100 * (completed + images[index].data.length * fraction) / size));
      progressBar.value = percent;
      progressLabel.textContent = images[index].name + " — " + percent + "%";
    });
    written = true;
    progressBar.value = 100;
    progressLabel.textContent = "All three images written and verified.";
    appendLog("\nFlash complete. All three images passed read-back MD5 verification.\n");
    try {
      await loader.after("hard_reset");
      status("Flash complete. Restart the device if it does not boot automatically.", "success");
    } catch (error) {
      appendLog("Automatic reset unavailable: " + error.message + "\n");
      status("Flash complete. Unplug and reconnect USB to restart.", "success");
    }
  } catch (error) {
    progressLabel.textContent = error.name === "NotFoundError" ? "No port selected." : "Flash did not complete. Check the log and retry.";
    if (error.name === "NotFoundError") status("No port selected. Click Flash to try again.");
    else showError(error);
  } finally {
    await releasePort();
    setBusy(false);
    if (!written) appendLog("You can retry with Flash. Close other serial apps and use the device's download mode if connection fails.\n");
  }
});

disconnectButton.addEventListener("click", async () => {
  setBusy(true);
  try {
    // A connected device is in the ROM/stub loader; return it to normal boot.
    await loader?.after("hard_reset");
  } catch (error) {
    appendLog("Reset unavailable: " + error.message + "\n");
  } finally {
    await releasePort();
    status("Disconnected. Restart the device if needed.");
    setBusy(false);
  }
});

window.addEventListener("beforeunload", (event) => {
  if (!busy) return;
  event.preventDefault();
  event.returnValue = "";
});

if (supported) {
  navigator.serial.addEventListener("disconnect", (event) => {
    if (event.target !== port || busy || unloading) return;
    unloading = true;
    releasePort().finally(() => {
      unloading = false;
      status("USB device disconnected. Reconnect, then click Flash.", "error");
    });
  });
  status("Downloading and verifying firmware...", "busy");
  loadFirmware(new URL("./", import.meta.url))
    .then((result) => {
      firmware = result;
      document.querySelectorAll("[data-file-check]").forEach((check) => {
        check.textContent = "✓";
        check.dataset.state = "verified";
        check.setAttribute("aria-label", "SHA-256 verified");
      });
      appendLog("Firmware ready: bootloader @ 0x0000, partitions @ 0x8000, application @ 0x10000.\nSHA-256 checks passed for all three files.\n");
      if (!busy && !loader) status("Ready. Connect M5StickS3 by USB, then click Flash.", "ready");
      updateButtons();
    })
    .catch(showError);
} else {
  status("Use desktop Chrome or Edge over HTTPS (or localhost) to flash via USB.", "error");
  appendLog("Web Serial is unavailable in this browser or this page is not secure.\n");
}
updateButtons();
