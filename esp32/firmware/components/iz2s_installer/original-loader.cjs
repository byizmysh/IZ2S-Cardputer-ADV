// Original IZ2S 0.7.0 PC loader: adapt only the network transition so the
// existing WIRELESS lobby is retained. Its TCP listener and the six programs
// sent by Panel remain unchanged. The 0.7.0 console presentation is applied
// by the unmodified PC loader before the four network statements are changed.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const ROOT = path.resolve(__dirname, '../../../..');
const ENGINE = path.join(ROOT, 'engines/iz2sciv-core');
const CONNECTION = path.join(ENGINE, 'connection');
const HASHES = {
    'payloads/core.js': '0bf0f313876f57fdecce5515cd4247083f6fe4e7cf633d112077a1157de608bd',
    'compress.js': '3e215e42c8708ba0c32b8b7512a8532c10a9dd57fa70c2044c4c7a74e538100d'
};
function assemble() {
    for (const [file, hash] of Object.entries(HASHES))
        assert.equal(createHash('sha256').update(fs.readFileSync(path.join(CONNECTION, file))).digest('hex'), hash,
            'Restore the original IZ2S 0.7.0 file: ' + file);
    const raw = fs.readFileSync(path.join(CONNECTION, 'payloads/core.js'), 'utf8');
    // Use the unchanged 0.7.0 PC loader presentation (console frame + banner).
    const original = require(path.join(CONNECTION, 'original-loader.cjs')).adapt(raw);
    const start = original.indexOf('        async function remote_js_loader() {');
    assert(start >= 0);
    const before = original.slice(0, start);
    let remote = original.slice(start);
    const reset = 'try { Network.resetNetworkCommunication(); } catch (e) {}';
    assert.equal(remote.split(reset).length - 1, 2);
    assert.equal(remote.split('get_current_ip()').length - 1, 2);
    // INADDR_ANY already accepts the lobby interface. ADV knows the Switch IP
    // from LDN authentication, so no route to an ordinary Wi-Fi gateway is
    // needed. Do not reset the lobby, even after a TCP listener setup failure.
    remote = remote.replaceAll(reset, '/* Keep the existing WIRELESS connection. */')
        .replaceAll('get_current_ip()', '"WIRELESS lobby"');
    return {source: before + remote, original, raw};
}
async function build() {
    const parts = assemble();
    const lines = await require(path.join(CONNECTION, 'compress.js'))(parts.source);
    for (const line of lines) assert(line.length + 1 <= 1000);
    return {...parts, lines};
}
if (require.main === module) build().then(({lines}) => {
    const [option, output, ...extra] = process.argv.slice(2);
    assert(option === '--out' && output && !extra.length);
    fs.writeFileSync(output, JSON.stringify(lines));
    console.log('IZ2S 0.7.0 PC loader, WIRELESS network only: ' + lines.length + ' chat fragments');
}).catch(error => { console.error(error); process.exitCode = 1; });
module.exports = {assemble, build, HASHES};
