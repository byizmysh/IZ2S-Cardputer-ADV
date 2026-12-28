import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { buildKeysBlob, crc32, DEFAULT_KEYS_FIELDS } from "./assets/keys.mjs";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const sample = [
  "# synthetic test values only",
  "aes_kek_generation_source = 00112233445566778899aabbccddeeff",
  "aes_key_generation_source = ffeeddccbbaa99887766554433221100",
  "master_key_00 = 0123456789abcdef0123456789abcdef",
  "master_key_12 = fedcba9876543210fedcba9876543210",
  "unrelated_key = deadbeef",
  "",
].join("\n");

assert.equal(crc32(new TextEncoder().encode("123456789")), 0xcbf43926);
const blob = buildKeysBlob(sample, {
  fields: DEFAULT_KEYS_FIELDS,
  blobBytes: 76,
  version: 1,
});
assert.equal(blob.length, 76);
assert.equal(Buffer.from(blob.subarray(0, 4)).toString("ascii"), "CIVK");

const temp = fs.mkdtempSync(path.join(os.tmpdir(), "iz2s-keys-"));
try {
  const keysPath = path.join(temp, "prod.keys");
  fs.writeFileSync(keysPath, sample);
  const expected = execFileSync("python3", [
    "-c",
    "import pathlib, sys; sys.path.insert(0, 'esp32/tools'); from flash import key_blob; "
    + "print(key_blob(pathlib.Path(sys.argv[1])).hex())",
    keysPath,
  ], { cwd: root, encoding: "utf8" }).trim();
  assert.equal(Buffer.from(blob).toString("hex"), expected);
  fs.writeFileSync(path.join(temp, "missing.keys"), "master_key_00 = " + "00".repeat(16) + "\n");
  assert.throws(
    () => buildKeysBlob(fs.readFileSync(path.join(temp, "missing.keys"), "utf8")),
    /missing/,
  );
  assert.throws(
    () => buildKeysBlob(sample.replace("00112233445566778899aabbccddeeff", "xyz")),
    /32 hexadecimal/,
  );
  console.log("keys test passed: CIVK blob matches esp32/tools/flash.py key_blob()");
} finally {
  fs.rmSync(temp, { recursive: true, force: true });
}
