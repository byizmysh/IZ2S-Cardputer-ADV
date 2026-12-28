// The IZ2S 0.7.0 build is a frozen reference, not a value regenerated from this tree.
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import {createHash} from 'node:crypto';
import {inflateRawSync} from 'node:zlib';
import {createRequire} from 'node:module';
import {fileURLToPath} from 'node:url';
import path from 'node:path';
export const BASELINE = 'iz2s-0.7.0-stock-kaihen-20261219.1-console2';
export const identity = bytes => ({bytes: bytes.length,
  sha256: createHash('sha256').update(bytes).digest('hex')});
export const reference = JSON.parse(await fs.readFile(new URL('../original-070.json', import.meta.url)));
export function bootstrapStage(source) {
  const require = createRequire(new URL('../../engines/iz2sciv-core/package.json', import.meta.url));
  const {parse} = require('acorn');
  const stages = [];
  function visit(node) {
    if (!node || typeof node !== 'object') return;
    if (node.type === 'CallExpression' && node.callee?.property?.name === 'offer' &&
        node.callee.object?.property?.name === '__cfsPersistInstaller') {
      assert.equal(node.arguments.length, 1);
      const object = node.arguments[0];
      assert.equal(object.type, 'ObjectExpression');
      const value = object.properties.find(p => (p.key.name ?? p.key.value) === 'stage')?.value;
      if (value?.type === 'Literal') stages.push(value.value);
      else {
        assert.equal(value?.type, 'TemplateLiteral');
        assert.equal(value.expressions.length, 0, 'Stage must be static, never evaluated');
        stages.push(value.quasis[0].value.cooked);
      }
    }
    for (const child of Object.values(node)) {
      if (Array.isArray(child)) child.forEach(visit);
      else if (child && typeof child === 'object') visit(child);
    }
  }
  visit(parse(source, {ecmaVersion: 'latest'}));
  assert.equal(stages.length, 1, 'Expected one original stage in bootstrap');
  assert.equal(typeof stages[0], 'string');
  return stages[0];
}
export function verifyOriginal({stage, installer, template, save}, expected = reference) {
  assert.equal(expected.format, 'iz2s.original-070.v1');
  assert.equal(expected.baselineCommit, BASELINE);
  const encoded = stage.toString('ascii').match(/B64\("([A-Za-z0-9+/=]+)"\)/)?.[1];
  assert(encoded, 'Original stage decoder missing');
  const standalone = inflateRawSync(Buffer.from(encoded, 'base64'));
  const records = {};
  for (const [name, bytes] of Object.entries({standalone, stage, installer, template, save})) {
    records[name] = identity(bytes);
    assert.deepEqual(records[name], expected[name], 'PC 0.7.0 baseline mismatch: ' + name);
  }
  return records;
}
if (process.argv[1] && path.resolve(process.argv[1]) === fileURLToPath(import.meta.url)) {
  assert.deepEqual(process.argv.slice(2), ['--bootstrap-stage']);
  const chunks = [];
  for await (const chunk of process.stdin) chunks.push(chunk);
  process.stdout.write(bootstrapStage(Buffer.concat(chunks).toString('ascii')));
}
