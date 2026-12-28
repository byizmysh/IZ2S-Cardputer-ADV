// Parse a user-supplied prod.keys and build the 76-byte CIVK record expected
// by the ADV firmware (iz2s_keys partition). No key material is sent anywhere.
export const DEFAULT_KEYS_FIELDS = [
  "aes_kek_generation_source",
  "aes_key_generation_source",
  "master_key_00",
  "master_key_12",
];

export function hexToBytes(hex) {
  if (typeof hex !== "string" || hex.length % 2 || !/^[0-9a-fA-F]+$/.test(hex)) {
    throw new Error("Invalid hexadecimal key value.");
  }
  const bytes = new Uint8Array(hex.length / 2);
  for (let i = 0; i < bytes.length; ++i) {
    bytes[i] = parseInt(hex.slice(i * 2, i * 2 + 2), 16);
  }
  return bytes;
}

export function crc32(bytes) {
  let crc = 0xffffffff;
  for (const byte of bytes) {
    crc ^= byte;
    for (let bit = 0; bit < 8; ++bit) {
      crc = (crc >>> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
    }
  }
  return (crc ^ 0xffffffff) >>> 0;
}

export function buildKeysBlob(text, options = {}) {
  const fields = options.fields || DEFAULT_KEYS_FIELDS;
  const blobBytes = options.blobBytes || 76;
  const version = options.version || 1;
  if (!Array.isArray(fields) || fields.length !== 4 || blobBytes !== 76) {
    throw new Error("Unsupported IZ2S key record layout.");
  }
  const values = {};
  const lines = String(text).replace(/^\uFEFF/, "").split(/\r?\n/);
  for (const raw of lines) {
    const line = raw.trim();
    if (!line || line.startsWith("#") || !line.includes("=")) continue;
    const index = line.indexOf("=");
    const name = line.slice(0, index).trim();
    const value = line.slice(index + 1).trim();
    if (!fields.includes(name)) continue;
    if (!/^[0-9a-fA-F]{32}$/.test(value)) {
      throw new Error(`Key ${name} must be 32 hexadecimal characters.`);
    }
    values[name] = value;
  }
  const missing = fields.filter(field => !values[field]);
  if (missing.length) throw new Error(`prod.keys is missing: ${missing.join(", ")}`);
  const blob = new Uint8Array(blobBytes);
  blob.set([0x43, 0x49, 0x56, 0x4b], 0); // CIVK
  const view = new DataView(blob.buffer);
  view.setUint16(4, version, true);
  view.setUint16(6, 0, true);
  let offset = 8;
  for (const field of fields) {
    blob.set(hexToBytes(values[field]), offset);
    offset += 16;
  }
  view.setUint32(72, crc32(blob.subarray(0, 72)), true);
  return blob;
}
