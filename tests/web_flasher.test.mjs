import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { createHash } from "node:crypto";
import { inflateSync } from "node:zlib";
import test from "node:test";
import {
  PARTS, FLASH_SIZE, validateManifest, validateImages, loadFirmware, flashFirmware,
} from "../web/flash-plan.mjs";
import { md5 } from "../web/vendor/md5.mjs";
import { ESPLoader } from "../web/vendor/esptool-js-0.7.1.mjs";

const web = new URL("../web/", import.meta.url);
const manifest = JSON.parse(await readFile(new URL("firmware/manifest.json", web), "utf8"));
const images = await Promise.all(manifest.parts.map(async (part) => ({
  name: part.name,
  address: part.offset,
  data: new Uint8Array(await readFile(new URL("firmware/" + part.name, web))),
})));
const cloneImages = () => images.map((image) => ({ ...image, data: image.data.slice() }));
const localFetch = async (url) => new Response(await readFile(url));

test("bundled firmware has exact ESP32-S3 offsets, hashes, and factory layout", async () => {
  const loaded = await loadFirmware(web, localFetch);
  assert.deepEqual(loaded.images.map((part) => part.address), [0, 0x8000, 0x10000]);
  assert.deepEqual(loaded.images.map((part) => part.data), images.map((part) => part.data));
  for (const [index, part] of manifest.parts.entries()) {
    assert.equal(createHash("sha256").update(images[index].data).digest("hex"), part.sha256);
    assert.equal(images[index].data.length, part.size);
    assert.ok(part.offset + part.size <= PARTS[index].limit);
  }
});

test("corrupt, truncated, or missing downloads never become flashable", async () => {
  for (const failure of ["corrupt", "truncated", "missing"]) {
    const fetchFile = async (url) => {
      if (!url.pathname.endsWith("/firmware.bin")) return localFetch(url);
      if (failure === "missing") return new Response("missing", { status: 404 });
      let data = images[2].data.slice();
      if (failure === "truncated") data = data.slice(0, -1);
      else data[100] ^= 1;
      return new Response(data);
    };
    await assert.rejects(loadFirmware(web, fetchFile), /verification failed|Incomplete download|Could not download/);
  }
});

test("manifest rejects wrong board, shifted offsets, oversized parts, and missing hashes", () => {
  for (const mutate of [
    (value) => { value.board = "m5stack-cplus2"; },
    (value) => { value.parts[0].offset = 0x1000; },
    (value) => { value.parts[2].size = FLASH_SIZE; },
    (value) => { value.parts[1].sha256 = ""; },
    (value) => { value.parts.pop(); },
  ]) {
    const value = structuredClone(manifest);
    mutate(value);
    assert.throws(() => validateManifest(value), /manifest/);
  }
});

test("raw image validation rejects merged images, wrong chips, and wrong factory offsets", () => {
  for (const mutate of [
    (value) => { value[2].data[12] = 0; },
    (value) => { value[0].address = 0x1000; },
    (value) => { value[2].data = new Uint8Array(FLASH_SIZE); },
    (value) => { new DataView(value[1].data.buffer).setUint32(36, 0x20000, true); },
    (value) => { new DataView(value[1].data.buffer).setUint32(40, 0x7f0000, true); },
  ]) {
    const value = cloneImages();
    mutate(value);
    assert.throws(() => validateImages(value));
  }
});

test("non-S3 and secure-download devices are rejected before flash writes", async () => {
  for (const settings of [
    { chip: { CHIP_NAME: "ESP32" } },
    { chip: { CHIP_NAME: "ESP32-S2" } },
    { chip: { CHIP_NAME: "ESP32-S3" }, secureDownloadMode: true },
  ]) {
    let touched = false;
    const loader = {
      ...settings,
      detectFlashSize: async () => { touched = true; return "8MB"; },
      writeFlash: async () => { touched = true; },
    };
    await assert.rejects(flashFirmware(loader, images));
    assert.equal(touched, false);
  }
});

test("incompatible or unknown flash sizes are rejected before writing", async () => {
  for (const size of ["4MB", "16MB", undefined]) {
    let wrote = false;
    const loader = {
      chip: { CHIP_NAME: "ESP32-S3" },
      detectFlashSize: async () => size,
      writeFlash: async () => { wrote = true; },
    };
    await assert.rejects(flashFirmware(loader, images), /requires 8 MB flash/);
    assert.equal(wrote, false);
  }
});

test("MD5 matches standard vectors and Node for all three real images", () => {
  for (const input of [new Uint8Array(), new TextEncoder().encode("abc"), ...images.map((image) => image.data)]) {
    assert.equal(Buffer.from(md5(input)).toString("hex"), createHash("md5").update(input).digest("hex"));
  }
});

function simulatedDevice(corruptReadback = false) {
  const memory = new Uint8Array(FLASH_SIZE).fill(0x5a);
  const writes = [];
  let active;
  let md5Reads = 0;
  const loader = new ESPLoader({
    transport: { getInfo: () => "simulated serial device", trace() {} },
    baudrate: 115200,
    terminal: { clean() {}, write() {}, writeLine() {} },
  });
  loader.chip = { CHIP_NAME: "ESP32-S3", BOOTLOADER_FLASH_OFFSET: 0 };
  loader.IS_STUB = true;
  loader.detectFlashSize = async () => "8MB";
  loader.eraseFlash = async () => { throw new Error("Full-chip erase must never be used."); };
  loader.flashDeflBegin = async (size, compressedSize, address) => {
    active = { size, address, chunks: [] };
    writes.push(active);
    memory.fill(0xff, address, Math.ceil((address + size) / 4096) * 4096);
    return Math.ceil(compressedSize / loader.FLASH_WRITE_SIZE);
  };
  loader.flashDeflBlock = async (chunk) => { active.chunks.push(chunk); };
  loader.flashDeflFinish = async () => {
    const data = inflateSync(Buffer.concat(active.chunks));
    assert.equal(data.length, active.size);
    memory.set(data, active.address);
  };
  loader.flashMd5sum = async (address, size) => {
    md5Reads++;
    if (corruptReadback) memory[address] ^= 1;
    return createHash("md5").update(memory.subarray(address, address + size)).digest("hex");
  };
  return { loader, memory, writes, get md5Reads() { return md5Reads; } };
}

test("real pinned esptool writes every image byte-for-byte and preserves NVS/LittleFS", async () => {
  const device = simulatedDevice();
  const progress = [];
  await flashFirmware(device.loader, images, (index, written, total) => {
    assert.ok(written >= 0 && written <= total);
    progress.push(index);
  });
  assert.deepEqual(device.writes.map((part) => part.address), [0, 0x8000, 0x10000]);
  assert.equal(device.md5Reads, 3);
  for (const image of images) {
    assert.deepEqual(device.memory.subarray(image.address, image.address + image.data.length), image.data);
  }
  assert.ok(device.memory.subarray(0x9000, 0x10000).every((byte) => byte === 0x5a));
  assert.ok(device.memory.subarray(0x4f0000).every((byte) => byte === 0x5a));
  assert.deepEqual([...new Set(progress)], [0, 1, 2]);
});

test("real pinned esptool aborts when flash read-back MD5 differs", async () => {
  const device = simulatedDevice(true);
  await assert.rejects(flashFirmware(device.loader, images), /MD5 of file does not match data in flash/);
  assert.equal(device.writes.length, 1);
});

test("transfer errors propagate instead of reporting success", async () => {
  const device = simulatedDevice();
  device.loader.flashDeflBlock = async () => { throw new Error("USB disconnected"); };
  await assert.rejects(flashFirmware(device.loader, images), /USB disconnected/);
  assert.equal(device.md5Reads, 0);
});
