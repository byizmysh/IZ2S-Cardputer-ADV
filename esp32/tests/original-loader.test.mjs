import test from 'node:test';
import assert from 'node:assert/strict';
import fs from 'node:fs/promises';
import path from 'node:path';
import os from 'node:os';
import vm from 'node:vm';
import {createHash} from 'node:crypto';
import {createRequire} from 'node:module';
import {fileURLToPath} from 'node:url';
import {execFileSync} from 'node:child_process';
import {buildPersistentImage} from '../../engines/iz2sciv-core/tools/persist-build.mjs';
import {verifyOriginal} from '../tools/verify-original.mjs';
const require=createRequire(import.meta.url);
const root=path.resolve(path.dirname(fileURLToPath(import.meta.url)),'../..');
const component=path.join(root,'esp32/firmware/components/iz2s_installer');
const loader=require(path.join(component,'original-loader.cjs'));
const transfer=require(path.join(component,'pc-transfer.cjs'));
const built=await buildPersistentImage({chain:true});
const template=await fs.readFile(path.join(root,'engines/iz2sciv-core/persist/save_template.bin'));
const chat=await loader.build();
const codecContext=vm.createContext({window:{},Uint8Array,DataView});
vm.runInContext(await fs.readFile(path.join(root,'engines/iz2sciv-core/persist/save-codec.js'),'utf8'),codecContext);
const save=Buffer.from(codecContext.window.__cfsSaveCodec.replace(new Uint8Array(template),
  built.image.stage,built.image.triggerTiming,built.image.hideTriggerText));
const temp=await fs.mkdtemp(path.join(os.tmpdir(),'iz2s-pc-wire-'));
const sync=require('node:fs');
let captureIndex=0;
function runCapture(command,args,options={}) {
  const file=path.join(temp,'command-'+(captureIndex++)+'.txt'),fd=sync.openSync(file,'w');
  try {execFileSync(command,args,{...options,stdio:['ignore',fd,'inherit']});}
  finally {sync.closeSync(fd);}
  return sync.readFileSync(file,'utf8');
}
const payload=Buffer.alloc(0x200000,255);
for(const [offset,data] of [[0,template],[0x180000,Buffer.from(built.bootstrap)]]) {
  const b64=data.toString('base64');payload.writeUInt32LE(b64.length,offset);payload.write(b64,offset+4,'ascii');
}
payload.fill(0,payload.length-64);payload.write('IZ2SPAY1',payload.length-64,'ascii');
payload.writeUInt32LE(1,payload.length-56);payload.writeUInt32LE(payload.length,payload.length-52);
createHash('sha256').update(payload.subarray(0,payload.length-64)).digest().copy(payload,payload.length-48);
await fs.writeFile(path.join(temp,'payload.bin'),payload);
execFileSync('python3',[path.join(root,'esp32/tools/original_loader.py')],{cwd:root,stdio:'inherit'});
execFileSync('cc',['-std=c11','-Wall','-Wextra','-Werror','-pedantic',
  '-fsanitize=address,undefined','-pthread','-include',path.join(component,'tests/pc_socket_mock.h'),
  '-I'+path.join(component,'tests'),'-I'+path.join(component,'include'),
  '-I'+path.join(component,'upstream'),'-I'+path.join(root,'esp32/firmware/main'),
  path.join(component,'iz2s_installer.c'),path.join(component,'upstream/pc_installer.c'),
  path.join(component,'tests/test_pc_tcp.c'),'-lcrypto','-o',path.join(temp,'sender')],{stdio:'inherit'});

async function captured(mode) {
  const out=path.join(temp,String(mode));await fs.mkdir(out);
  const result=JSON.parse(runCapture(path.join(temp,'sender'),[path.join(temp,'payload.bin'),out,String(mode)],
    {env:{...process.env,ASAN_OPTIONS:'detect_leaks=0'}}));
  const names=(await fs.readdir(out)).sort((a,b)=>parseInt(a)-parseInt(b));
  const programs=await Promise.all(names.map(n=>fs.readFile(path.join(out,n),'utf8')));
  return {result,programs};
}
async function execute(programs,fault='') {
  const files=new Map(),events=[],logs=[];
  let commits=0,disposed=0;
  const backend={
    freeSpace:()=>0x1000000,exists:name=>files.has(name),delete:name=>files.delete(name),mkdir(){},
    read:async()=>new Uint8Array(Buffer.from('[Shell]\nShowIntroSequences 1\n')),
    writeAt:async()=>({ok:true}),
    writeNew:async(name,value)=>{files.set(name,Buffer.from(value));events.push('write:'+name);},
    rename:(from,to)=>{files.set(to,files.get(from));files.delete(from);},
    verify:async(name,value)=>{
      events.push('verify:'+name);
      if(fault==='readback'&&!name.endsWith('.tmp'))throw Error('mock readback failed');
      assert.deepEqual(files.get(name),Buffer.from(value));
    },
    commit:()=>{commits++;events.push('commit');return {ok:fault!=='commit',error:'mock commit failure'};},
    dispose:()=>{disposed++;}
  };
  const context=vm.createContext({Uint8Array,DataView,setTimeout:f=>f(),log:async x=>logs.push(String(x)),
    sdk_base:0n,read32(){},read64(){},read8(){},write32(){},write8(){},
    read_buffer(){},write_buffer(){},malloc(){},free(){},call_rop(){}});
  context.window=context;
  Object.defineProperty(context,'__cfsCreateSaveFS',{set(){},get(){return ()=>backend;}});
  for(const program of programs)await vm.runInContext(program,context);
  assert.equal(Object.hasOwn(context,'__cfsPersistInstaller'),false);
  return {files,events,logs,commits,disposed};
}

test('only four network statements differ; complete 0.7.0 loader survives the actual chat decoder',async()=>{
  const raw=await fs.readFile(path.join(root,'engines/iz2sciv-core/connection/payloads/core.js'),'utf8');
  const themed=require(path.join(root,'engines/iz2sciv-core/connection/original-loader.cjs')).adapt(raw);
  assert.equal(chat.raw,raw);
  assert.equal(chat.original,themed);
  const restored=chat.source.replaceAll('/* Keep the existing WIRELESS connection. */',
    'try { Network.resetNetworkCommunication(); } catch (e) {}')
    .replaceAll('"WIRELESS lobby"','get_current_ip()');
  assert.equal(restored,themed);
  assert.equal((chat.source.match(/Keep the existing WIRELESS connection/g)||[]).length,2);
  assert.equal((chat.source.match(/"WIRELESS lobby"/g)||[]).length,2);
  assert(!chat.source.includes('Network.resetNetworkCommunication()'));
  const compress=require(path.join(root,'engines/iz2sciv-core/connection/compress.js'));
  assert.deepEqual(chat.lines,await compress(chat.source));assert.equal(chat.lines.length,24);
  let decoded='',tick;
  const context=vm.createContext({document:{body:{}},setInterval:f=>(tick=f,1),clearInterval(){}});
  context.window=context;context.eval=source=>{
    if(source.startsWith('function b25('))return vm.runInContext(source,context);
    decoded=source;
  };
  for(const line of chat.lines) {
    assert(line.length+1<=1000);
    vm.runInContext('(function(){'+line.match(/onerror="([^"]*)"/)[1]+'})()',context);
  }
  tick();
  const {code}=await require(path.join(root,'engines/iz2sciv-core/node_modules/terser'))
    .minify(chat.source,{compress:true,mangle:true,module:true});
  assert.equal(decoded,code);
  assert(!decoded.includes('cardputer_udp_loader'));
  console.log('Original PC 0.7.0 loader except four network statements: 24 fragments, actual decoder round trip passed.');
});
test('all five save artifacts and payload contents match the pinned ADV 0.7.1 baseline',()=>{
  verifyOriginal({stage:Buffer.from(built.image.stage),installer:Buffer.from(built.bootstrap),template,save});
  assert.equal(createHash('sha256').update(payload).digest('hex'),
    '8ebf7c2ad95a8a6b154bd42f05abceb6fd20f3f298602e78cf05c91308048823');
});
test('actual C TCP sender emits all six exact PC programs despite partial writes and EAGAIN',async()=>{
  const c=await captured(0);
  assert.equal(c.result.state,6);assert.equal(c.programs.length,6);
  const token=c.programs[1].match(/stageChunk\("([a-f0-9]{32})"/)[1];
  const expected=await transfer.programs(Buffer.from(built.bootstrap),template,token);
  assert.deepEqual(c.programs,expected.map(x=>x.text));
  const run=await execute(c.programs);
  assert.deepEqual(run.files.get('save:/saves/Single/IZ2SCIV.Civ7Save'),save);
  assert.equal(run.commits,1);assert.equal(run.disposed,1);
  assert(run.events.indexOf('commit')<run.events.indexOf('verify:save:/saves/Single/IZ2SCIV.Civ7Save'));
  assert(run.logs.includes('Installed. Restart the game, then open Load Game menu.'));
});
test('template retry repeats the exact idempotent PC command; installation occurs only once',async()=>{
  const c=await captured(1);assert.equal(c.programs.length,7);
  assert.equal(c.programs[1],c.programs[2]);
  const run=await execute(c.programs);
  assert.equal(run.commits,1);assert.deepEqual(run.files.get('save:/saves/Single/IZ2SCIV.Civ7Save'),save);
});
test('early cancellation, late cancellation, no queued restart and TCP failures keep truthful states',async()=>{
  for(const mode of [2,3,4,5,6,7,8,9,10,11]) {
    const c=await captured(mode);assert.equal(c.result.busy,0);
    if([3,4,5,10,11].includes(mode))assert.equal(c.result.state,10);
    if([6,7].includes(mode))assert.equal(c.programs.length,0);
  }
});
test('unchanged PC final wrapper reports commit/readback failures and always disposes',async()=>{
  const commands=(await transfer.programs(Buffer.from(built.bootstrap),template)).map(x=>x.text);
  for(const fault of ['commit','readback']) {
    const run=await execute(commands,fault);
    assert(run.logs.some(x=>x.startsWith('Installation failed: ')));
    assert(!run.logs.includes('Installed. Restart the game, then open Load Game menu.'));
    assert.equal(run.disposed,1);
  }
});
test('generated C literal chat strings equal all 24 adapted loader input lines',async()=>{
  const source='#include <stdio.h>\n#include "chat_payload.h"\nint main(void){for(int i=0;i<CHAT_LINE_COUNT;i++)puts(CHAT_LINES[i]);}\n';
  const c=path.join(temp,'chat.c'),bin=path.join(temp,'chat');
  await fs.writeFile(c,source);
  execFileSync('cc',['-std=c11','-Wall','-Wextra','-Werror','-I'+path.join(component,'upstream'),c,'-o',bin],{stdio:'inherit'});
  assert.deepEqual(runCapture(bin,[]).trimEnd().split('\n'),chat.lines);
});
test.after(async()=>fs.rm(temp,{recursive:true,force:true}));
