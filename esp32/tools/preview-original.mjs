// Render only the untouched 0.7.0 PC logger with illustrative host-side messages.
import fs from 'node:fs/promises';
import assert from 'node:assert/strict';
import {createRequire} from 'node:module';
import {fileURLToPath} from 'node:url';
const require=createRequire(import.meta.url);
const connection=fileURLToPath(new URL('../../engines/iz2sciv-core/connection/',import.meta.url));
const original=await fs.readFile(connection+'/payloads/core.js','utf8');
const themed=require(connection+'/original-loader.cjs').adapt(original);
const start=themed.indexOf('    window.log = function lazyLog(msg) {');
const end=themed.indexOf('    function sleep(ms)',start);
assert(start>0&&end>start);
const logger=themed.slice(start,end).replace(/[ \t]+$/gm,'');
const common=['IZCIV by IZMYSH','Awaiting payload at WIRELESS lobby:9026'];
for(const [name,lines] of Object.entries({
    'switch-transfer':[...common,'Executing payload...','IZ2SCiv persistence installer ready.',
        'Installer ready.','Executed successfully','Awaiting payload at WIRELESS lobby:9026',
        'Executing payload...','Template 1/4 received.','Executed successfully',
        'Awaiting payload at WIRELESS lobby:9026'],
    'switch-installed':[...common,'Executing payload...',
        'IZ2SCiv persistence installer ready.','Installer ready.',
        ...[1,2,3,4].map(i=>'Template '+i+'/4 received.'),
        'Installing…','Verifying staged save...',"Introduction's cinematics disabled",
        'Verifying installed save...','Installed. Restart the game, then open Load Game menu.']
})) {
    await fs.writeFile(new URL('../reports/ui-preview/'+name+'.html',import.meta.url),
        '<!doctype html><meta charset="utf-8"><title>OriginalLoader host preview — not a Switch capture</title>\n'+
        '<body><script>\n// Headless preview scheduler only; firmware keeps native requestAnimationFrame.\nwindow.requestAnimationFrame=f=>setTimeout(f,16);\n'+logger+'\n(async()=>{for(const text of '+JSON.stringify(lines)+')await log(text);window.__previewReady=true;})();</script>\n');
}
