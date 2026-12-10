'use strict';
// The zip handling of the web build's save download and upload (packaging/web/saves.js). IndexedDB is the browser's.
const assert = require('assert');
const fs = require('fs');
const zlib = require('zlib');

const ChocoSaves = new Function(fs.readFileSync(process.argv[2], 'utf8') + '\nreturn ChocoSaves;')();
const bytes = (s) => new Uint8Array(Buffer.from(s));
const files = {
  'users.txt': bytes('choco3-users 1\ncurrent 0\nZoë\tZoë\nA_B\tA%25B\n'),
  'profiles/Zoë/save.txt': bytes('x'.repeat(5000)),
  'prefs.txt': bytes(''),
};

// The same zip with its first entry deflated, as other archivers write them.
function deflated(name, text) {
  const raw = Buffer.from(text), packed = zlib.deflateRawSync(raw);
  const zip = Buffer.from(ChocoSaves.zip({ [name]: bytes(text) }));
  const head = 30 + Buffer.byteLength(name);
  const out = Buffer.concat([zip.subarray(0, head), packed, zip.subarray(head + raw.length)]);
  out.writeUInt16LE(8, 8);
  out.writeUInt32LE(packed.length, 18);
  const central = head + packed.length;
  out.writeUInt16LE(8, central + 10);
  out.writeUInt32LE(packed.length, central + 20);
  out.writeUInt32LE(central, out.length - 22 + 16);
  return new Uint8Array(out);
}

(async () => {
  const zipped = ChocoSaves.zip(files);
  const back = await ChocoSaves.unzip(zipped);
  assert.deepStrictEqual(Object.keys(back).sort(), Object.keys(files).sort());
  for (const p of Object.keys(files)) assert(Buffer.from(back[p]).equals(Buffer.from(files[p])), p);

  const small = await ChocoSaves.unzip(deflated('users.txt', 'choco3-users 1\n'.repeat(50)));
  assert.strictEqual(small['users.txt'].length, 750);

  const folder = ChocoSaves.userFolder(back);
  assert.deepStrictEqual(folder.players, ['Zoë', 'A%B']);

  // A zipped folder, with what macOS adds.
  const wrapped = { '__MACOSX/Chocolatier3/._users.txt': bytes('junk'), 'Chocolatier3/.DS_Store': bytes('junk') };
  for (const p of Object.keys(files)) wrapped['Chocolatier3/' + p] = files[p];
  assert.deepStrictEqual(Object.keys(ChocoSaves.userFolder(wrapped).files).sort(), Object.keys(files).sort());

  assert.throws(() => ChocoSaves.userFolder({ 'save.txt': bytes('') }), /no users\.txt/);
  assert.throws(() => ChocoSaves.userFolder({ 'users.txt': bytes('hello') }), /not an OpenConche/);
  assert.throws(() => ChocoSaves.userFolder({ 'a/users.txt': files['users.txt'], 'b/users.txt': files['users.txt'] }),
                /more than one/);
  assert.throws(() => ChocoSaves.userFolder({ 'users.txt': files['users.txt'], '../x': bytes('') }), /bad file name/);
  await assert.rejects(ChocoSaves.unzip(bytes('not a zip at all, but long enough')), /not a zip/);
  const broken = zipped.slice();
  broken[Buffer.from(zipped).indexOf('xxxx')] ^= 1; // inside a file's data
  await assert.rejects(ChocoSaves.unzip(broken), /damaged/);

  console.log('web saves zip: ok');
})().catch((e) => { console.error(e); process.exit(1); });
