import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import {createHash} from 'node:crypto';
import {encodeBlob, makeStorage} from '../tools/prepare-bundle.mjs';

const board = JSON.parse(await fs.readFile(new URL('../board.json', import.meta.url)));

test('real IZ2S template fits and round trips through the transport blob', async () => {
  const bytes = await fs.readFile(new URL('../../engines/iz2sciv-core/persist/save_template.bin', import.meta.url));
  const result = encodeBlob(bytes, board.blobRegions.template.size);
  assert.equal(result.readUInt32LE(), result.length - 4);
  assert.deepEqual(Buffer.from(result.subarray(4).toString(), 'base64'), bytes);
});

test('storage has independent nonoverlapping regions and erased unused space', () => {
  const {image, records} = makeStorage(board, Buffer.from('template'), Buffer.from('installer'));
  for (const [name, value] of Object.entries(records)) {
    const length = image.readUInt32LE(value.offset);
    assert.equal(Buffer.from(image.subarray(value.offset + 4, value.offset + 4 + length).toString(), 'base64').toString(), name);
    assert.equal(image[value.offset + 4 + length], 0xff);
  }
  const footer = board.payloadFooter.offset;
  assert.equal(image.subarray(footer, footer + 8).toString(), 'IZ2SPAY1');
  assert.equal(image.readUInt32LE(footer + 8), 1);
  assert.equal(image.readUInt32LE(footer + 12), image.length);
  assert.deepEqual(image.subarray(footer + 16, footer + 48), createHash('sha256').update(image.subarray(0, footer)).digest());
  assert(image.subarray(footer + 48).every(v => v === 0));
  const end = records.installer.offset + records.installer.encodedBytes;
  assert(image.subarray(end, footer).every(v => v === 0xff));
});

test('rejects empty and oversized installer data before generating a flash image', () => {
  assert.throws(() => encodeBlob(Buffer.alloc(0), 16));
  assert.throws(() => encodeBlob(Buffer.alloc(10), 16));
  assert.equal(encodeBlob(Buffer.alloc(9), 16).length, 16);
});

test('rejects overlapping or out-of-range storage layouts', () => {
  for (const region of [{offset: 0, size: 12}, {offset: 4000000, size: 1000000}]) {
    const invalid = structuredClone(board);
    invalid.blobRegions.installer = region;
    assert.throws(() => makeStorage(invalid, Buffer.from('T'), Buffer.from('J')));
  }
});
