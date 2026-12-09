import { md5 } from "./vendor/md5.mjs";

export const CHIP = "ESP32-S3";
export const FLASH_SIZE = 0x800000;
export const APP_OFFSET = 0x10000;
export const APP_SIZE = 0x4e0000;
export const PARTS = Object.freeze([
  Object.freeze({ name: "bootloader.bin", offset: 0x0000, limit: 0x8000 }),
  Object.freeze({ name: "partitions.bin", offset: 0x8000, limit: 0x9000 }),
  Object.freeze({ name: "firmware.bin", offset: APP_OFFSET, limit: APP_OFFSET + APP_SIZE }),
]);

export function hexDigest(bytes) {
  return Array.from(bytes, (byte) => byte.toString(16).padStart(2, "0")).join("");
}

export function validateManifest(manifest) {
  if (manifest?.chip !== CHIP || manifest?.board !== "m5stack-sticks3" ||
      manifest?.flashSize !== FLASH_SIZE || manifest?.parts?.length !== PARTS.length) {
    throw new Error("Firmware manifest is not for M5StickS3 (ESP32-S3, 8 MB).");
  }
  PARTS.forEach((expected, index) => {
    const part = manifest.parts[index];
    if (part.name !== expected.name || part.offset !== expected.offset ||
        !Number.isInteger(part.size) || part.size < 1 ||
        part.size > expected.limit - expected.offset ||
        !/^[a-f0-9]{64}$/.test(part.sha256)) {
      throw new Error("Invalid firmware manifest entry: " + expected.name);
    }
  });
  return manifest;
}

export function validateImages(images) {
  if (images.length !== PARTS.length) throw new Error("All three firmware images are required.");
  PARTS.forEach((expected, index) => {
    const image = images[index];
    if (image.name !== expected.name || image.address !== expected.offset ||
        !(image.data instanceof Uint8Array) || image.data.length === 0 ||
        image.data.length > expected.limit - expected.offset) {
      throw new Error("Invalid image or offset: " + expected.name);
    }
    if (expected.name !== "partitions.bin") {
      if (image.data.length < 24 || image.data[0] !== 0xe9 ||
          new DataView(image.data.buffer, image.data.byteOffset, image.data.byteLength)
            .getUint16(12, true) !== 9) {
        throw new Error(expected.name + " is not an ESP32-S3 image.");
      }
    }
  });

  const table = images[1].data;
  const view = new DataView(table.buffer, table.byteOffset, table.byteLength);
  let factoryFound = false;
  const partitions = [];
  for (let offset = 0; offset + 32 <= table.length; offset += 32) {
    if (view.getUint16(offset, true) !== 0x50aa) break;
    const start = view.getUint32(offset + 4, true);
    const size = view.getUint32(offset + 8, true);
    if (start < 0x9000 || size === 0 || start + size > FLASH_SIZE ||
        partitions.some((part) => start < part.end && start + size > part.start)) {
      throw new Error("Invalid or overlapping flash partitions.");
    }
    partitions.push({ start, end: start + size });
    if (table[offset + 2] === 0 && table[offset + 3] === 0) {
      if (start !== APP_OFFSET || size !== APP_SIZE) {
        throw new Error("Factory partition does not match the M5StickS3 flash layout.");
      }
      factoryFound = true;
    }
  }
  if (!factoryFound) throw new Error("M5StickS3 factory application partition is missing.");
  return images;
}

export async function loadFirmware(baseUrl, fetchFile = fetch, cryptoApi = globalThis.crypto) {
  const manifestResponse = await fetchFile(new URL("firmware/manifest.json", baseUrl), { cache: "no-cache" });
  if (!manifestResponse.ok) throw new Error("Could not download the firmware manifest.");
  const manifest = validateManifest(await manifestResponse.json());
  const images = await Promise.all(manifest.parts.map(async (part) => {
    const response = await fetchFile(new URL("firmware/" + part.name, baseUrl), { cache: "no-cache" });
    if (!response.ok) throw new Error("Could not download " + part.name + ".");
    const data = new Uint8Array(await response.arrayBuffer());
    if (data.length !== part.size) throw new Error("Incomplete download: " + part.name);
    const digest = hexDigest(new Uint8Array(await cryptoApi.subtle.digest("SHA-256", data)));
    if (digest !== part.sha256) throw new Error("SHA-256 verification failed: " + part.name);
    return { name: part.name, address: part.offset, data };
  }));
  return { manifest, images: validateImages(images) };
}

export function assertSupportedChip(loader) {
  if (loader?.chip?.CHIP_NAME !== CHIP) {
    throw new Error("This firmware requires an ESP32-S3. Detected: " + (loader?.chip?.CHIP_NAME || "unknown chip") + ".");
  }
  if (loader.secureDownloadMode) {
    throw new Error("Secure Download Mode is not supported by this installer.");
  }
}

export async function flashFirmware(loader, images, reportProgress) {
  assertSupportedChip(loader);
  validateImages(images);
  const detectedSize = await loader.detectFlashSize();
  if (detectedSize !== "8MB") {
    throw new Error("M5StickS3 requires 8 MB flash. Detected: " + (detectedSize || "unknown") + ".");
  }
  // Keep image headers byte-for-byte; erase only sectors covered by these three images.
  await loader.writeFlash({
    fileArray: images.map(({ data, address }) => ({ data, address })),
    flashMode: "keep",
    flashFreq: "keep",
    flashSize: "keep",
    eraseAll: false,
    compress: true,
    calculateMD5Hash: (data) => hexDigest(md5(data)),
    reportProgress,
  });
}
