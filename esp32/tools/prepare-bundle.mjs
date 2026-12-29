#!/usr/bin/env node
// Package the existing IZ2S installer. Never connect to a console or read keys.
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import path from 'node:path';
import {fileURLToPath} from 'node:url';
import {createHash} from 'node:crypto';
import {buildPersistentImage} from '../../engines/iz2sciv-core/tools/persist-build.mjs';
import {loadIz2sRuntime} from '../../engines/iz2sciv-core/tools/iz2s-runtime.mjs';
import {verifyOriginal} from './verify-original.mjs';

export const ROOT = fileURLToPath(new URL('../../', import.meta.url));
const sha256 = bytes => createHash('sha256').update(bytes).digest('hex');
const KIT_FILES = ['INSTALL.txt', 'IZ2SCIV.Civ7Save', 'SHA256SUMS.txt', 'compatibility.json', 'iz2sciv-core-sd.zip'];
// The PC distribution is an external input, not a second application tree in
// this firmware repository. Accept the exact stock 0.7.0 archive only.
const STOCK_SD_SHA256 = '9e4c34beb36120e485664828c9323439be3b5629a8f32da7914bedd72e33c39e';

export async function readInstallKit(directory) {
  const stat = await fs.lstat(directory);
  assert(stat.isDirectory() && !stat.isSymbolicLink(), 'Install kit must be a regular directory');
  assert.deepEqual((await fs.readdir(directory)).sort(), [...KIT_FILES].sort(), 'Unexpected install kit files');
  const files = {};
  for (const name of KIT_FILES) {
    const source = path.join(directory, name);
    const info = await fs.lstat(source);
    assert(info.isFile() && !info.isSymbolicLink(), 'Non-regular install kit file: ' + name);
    files[name] = await fs.readFile(source);
  }
  assert.equal(sha256(files['iz2sciv-core-sd.zip']), STOCK_SD_SHA256, 'Not the stock IZ2S 0.7.0 SD archive');
  const compatibility = JSON.parse(files['compatibility.json']);
  assert.equal(compatibility.format, 'iz2s.install-kit.v1');
  assert.equal(compatibility.revision, 'IZ2S-0.7.0');
  assert.equal(compatibility.runtimeFingerprint,
    sha256(await fs.readFile(path.join(ROOT, 'engines/iz2sciv-core/load-game-runtime/package-manifest.json'))));
  assert.deepEqual(compatibility.runtime, loadIz2sRuntime());
  assert.deepEqual(Object.keys(compatibility.files).sort(),
    ['INSTALL.txt', 'IZ2SCIV.Civ7Save', 'iz2sciv-core-sd.zip'].sort());
  for (const [name, record] of Object.entries(compatibility.files))
    assert.deepEqual({bytes: files[name].length, sha256: sha256(files[name])}, record, name);
  const sums = KIT_FILES.filter(name => name !== 'SHA256SUMS.txt')
    .map(name => sha256(files[name]) + '  ' + name).sort();
  assert.deepEqual(files['SHA256SUMS.txt'].toString('utf8').trimEnd().split('\n').sort(), sums,
    'Install kit checksum inventory differs');
  return {files, compatibility};
}

export function encodeBlob(bytes, capacity) {
  assert(bytes.length > 0, 'Empty installer blob');
  const encoded = Buffer.from(bytes.toString('base64'), 'ascii');
  assert(encoded.length + 4 <= capacity, 'Installer blob exceeds its flash region');
  const result = Buffer.alloc(encoded.length + 4);
  result.writeUInt32LE(encoded.length);
  encoded.copy(result, 4);
  assert.deepEqual(Buffer.from(result.subarray(4).toString('ascii'), 'base64'), bytes);
  return result;
}

export function makeStorage(board, template, installer) {
  const storage = board.partitions.find(p => p.name === 'iz2s_payload');
  assert(storage && storage.offset + storage.size <= board.flashBytes);
  const image = Buffer.alloc(storage.size, 0xff);
  const records = {};
  let end = 0;
  for (const [name, region] of Object.entries(board.blobRegions).sort((a, b) => a[1].offset - b[1].offset)) {
    assert(Number.isSafeInteger(region.offset) && Number.isSafeInteger(region.size));
    assert(region.offset >= end && region.size > 4 && region.offset + region.size <= board.payloadFooter.offset,
      'Overlapping or invalid blob region: ' + name);
    end = region.offset + region.size;
  }
  for (const [name, bytes] of Object.entries({template, installer})) {
    const region = board.blobRegions[name];
    assert(region, 'Missing blob region: ' + name);
    const encoded = encodeBlob(bytes, region.size);
    encoded.copy(image, region.offset);
    records[name] = {offset: region.offset, capacity: region.size,
      bytes: bytes.length, sha256: sha256(bytes), encodedBytes: encoded.length};
  }
  const footer = board.payloadFooter;
  assert.equal(footer.offset, storage.size - 64);
  assert.equal(footer.size, 64);
  assert.equal(footer.magic, 'IZ2SPAY1');
  assert.equal(footer.version, 1);
  const digest = createHash('sha256').update(image.subarray(0, footer.offset)).digest();
  image.fill(0, footer.offset);
  image.write(footer.magic, footer.offset, 'ascii');
  image.writeUInt32LE(footer.version, footer.offset + 8);
  image.writeUInt32LE(storage.size, footer.offset + 12);
  digest.copy(image, footer.offset + 16);
  return {image, records};
}

export async function prepareBundle(output, installKit) {
  const board = JSON.parse(await fs.readFile(path.join(ROOT, 'esp32/board.json')));
  assert.equal(board.id, 'cardputer-adv');
  assert.equal(board.flashBytes, 8 * 1024 * 1024);
  const pkg = JSON.parse(await fs.readFile(path.join(ROOT, 'package.json')));
  assert.equal(pkg.version, '0.7.1', 'The ESP32 branch targets IZ2S ADV 0.7.1');
  assert(installKit, 'Supply the stock IZ2S 0.7.0 install kit with --install-kit');
  const {files, compatibility} = await readInstallKit(installKit);
  await buildPersistentImage({chain: true});
  const dist = path.join(ROOT, 'engines/iz2sciv-core/dist/persist');
  const [template, installer, image] = await Promise.all([
    fs.readFile(path.join(dist, 'save-template.bin')),
    fs.readFile(path.join(dist, 'persist-bootstrap.js')),
    fs.readFile(path.join(dist, 'install-image.json'), 'utf8').then(JSON.parse),
  ]);
  assert.equal(image.bootRevision, compatibility.saveBootRevision);
  assert.equal(image.minifyPayload, false);
  assert.equal(image.installModeVersion, undefined, 'Use the unmodified PC 0.7.0 image');
  verifyOriginal({template, installer,
    stage: await fs.readFile(path.join(dist, 'standalone.js')),
    save: files['IZ2SCIV.Civ7Save']});
  const storage = makeStorage(board, template, installer);
  // mkdir without recursive prevents mixing a previous bundle with a new one.
  await fs.mkdir(output);
  await fs.mkdir(path.join(output, 'switch-sd'));
  for (const [name, bytes] of Object.entries(files))
    await fs.writeFile(path.join(output, 'switch-sd', name), bytes, {flag: 'wx'});
  await fs.writeFile(path.join(output, 'storage.bin'), storage.image, {flag: 'wx'});
  const sdKit = {};
  for (const [name, bytes] of Object.entries(files)) {
    sdKit[name] = {bytes: bytes.length, sha256: sha256(bytes)};
  }
  const manifest = {
    format: 'iz2s.esp32.bundle.v2', board: board.id, version: pkg.version,
    storageFormat: 'iz2s.flash-payload.v1', cardputerSdRequired: false,
    baselineCommit: 'iz2s-0.7.0-stock-kaihen-20261219.1-console2',
    bootRevision: image.bootRevision,
    layoutSha256: sha256(await fs.readFile(path.join(ROOT, 'esp32/board.json'))),
    blobs: storage.records,
    storage: {file: 'storage.bin', bytes: storage.image.length, sha256: sha256(storage.image)},
    compatibility: 'switch-sd/compatibility.json',
    sdKit,
    keysIncluded: false,
    hardwareValidated: false,
  };
  await fs.writeFile(path.join(output, 'bundle.json'), JSON.stringify(manifest, null, 2) + '\n', {flag: 'wx'});
  console.log(JSON.stringify({output, ...manifest}, null, 2));
  return manifest;
}

if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  const [output, option, installKit, ...extra] = process.argv.slice(2);
  assert(output && option === '--install-kit' && installKit && !extra.length,
    'Usage: node esp32/tools/prepare-bundle.mjs NEW_OUTPUT_DIRECTORY --install-kit STOCK_KIT_DIRECTORY');
  await prepareBundle(path.resolve(output), path.resolve(installKit));
}
