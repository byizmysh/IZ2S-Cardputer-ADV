// Derive the wire programs from the pinned PC installer itself.
// No alternate Switch installer, wrapper or completion protocol is generated.
'use strict';
const fs = require('node:fs/promises');
const path = require('node:path');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const ROOT = path.resolve(__dirname, '../../../..');
const {parse} = require(path.join(ROOT, 'engines/iz2sciv-core/node_modules/acorn'));
const SOURCE_SHA = 'b0f83872512ce0a3fcf54e8f4ccf9a22b1486775167a4dddde724170971096cd';
const TOKEN = '0123456789abcdef0123456789abcdef';
const sha = value => createHash('sha256').update(value).digest('hex');
async function programs(bootstrap, template, token=TOKEN) {
    const source = await fs.readFile(path.join(ROOT, 'engines/iz2sciv-core/tools/persist-install.mjs'), 'utf8');
    assert.equal(sha(source), SOURCE_SHA, 'Restore the original PC persist-install.mjs');
    const ast = parse(source, {ecmaVersion:'latest',sourceType:'module'});
    const names = new Set(['requireMarker','runTask','install']);
    const functions = ast.body.filter(n => n.type==='FunctionDeclaration' && names.has(n.id.name));
    assert.equal(functions.length,3);
    const calls = [];
    const context = vm.createContext({
        Buffer, CHUNK_BYTES:400000, MAX_LOADER_BYTES:500000,
        TEMPLATE_SHA256:'32fa8a0d6dd0a480d8e541e63ea44c4619bc6f7be4282cfc3cb6a4f6d305dfae',
        sha256:sha, randomUUID:()=>token, console:{log(){}},
        readFile:async name=>name==='bootstrap'?bootstrap:template,
        send:async(host,port,code,timeout=60000)=>{
            const text = Buffer.from(code).toString('ascii');
            calls.push({text,timeout});
            if(calls.length===1)return 'Installer ready.\n';
            if(calls.length<=5)return 'Template '+(calls.length-1)+'/4 received.\n';
            return 'Installed. Restart the game, then open Load Game menu.\n';
        }
    });
    await vm.runInContext(functions.map(n=>source.slice(n.start,n.end)).join('\n')+
        '\ninstall("switch",9026,"bootstrap","template")',context);
    assert.equal(calls.length,6);
    return calls;
}
async function constants() {
    const manifest = JSON.parse(await fs.readFile(path.join(ROOT,'esp32/original-070.json')));
    const bootstrap = await fs.readFile(path.join(ROOT,'engines/iz2sciv-core/dist/persist/persist-bootstrap.js'));
    const template = await fs.readFile(path.join(ROOT,'engines/iz2sciv-core/persist/save_template.bin'));
    assert.equal(sha(bootstrap),manifest.installer.sha256);
    assert.equal(sha(template),manifest.template.sha256);
    const calls = await programs(bootstrap,template);
    const base64 = template.toString('base64');
    assert(calls[0].text.startsWith(bootstrap.toString('ascii')));
    const stages = calls.slice(1,5).map((call,index)=>{
        const offset=index*400000, data=base64.slice(offset,offset+400000);
        const at=call.text.indexOf(data);
        assert(at>0 && call.text.indexOf(data,at+1)===-1);
        const prefix=call.text.slice(0,at);
        assert.equal(prefix.split(TOKEN).length,2);
        return {offset,length:data.length,prefix:prefix.replace(TOKEN,'%s'),suffix:call.text.slice(at+data.length),
            marker:'Template '+(index+1)+'/4 received.',timeout:call.timeout};
    });
    return {sourceSha256:SOURCE_SHA,bootstrapSuffix:calls[0].text.slice(bootstrap.length),
        bootstrapMarker:'Installer ready.',bootstrapTimeout:calls[0].timeout,
        stages,install:calls[5].text,installTimeout:calls[5].timeout,
        installMarker:'Installed. Restart the game, then open Load Game menu.'};
}
if(require.main===module)constants().then(result=>{
    const [option,out,...extra]=process.argv.slice(2);
    assert(option==='--out'&&out&&!extra.length);
    return fs.writeFile(out,JSON.stringify(result));
}).catch(error=>{console.error(error);process.exitCode=1;});
module.exports={programs,constants,SOURCE_SHA,TOKEN};
