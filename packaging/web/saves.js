// Download and upload of a game's user folder from the web build's chooser (index.html), to move saves between
// machines. The zip holds the folder's files as a native build keeps them (users.txt, profiles/..., sdk/Users.h). The
// folder is read and written straight in IndexedDB, in the layout of Emscripten's IDBFS (libidbfs.js): database
// "/user" (the mount point), version 21, store "FILE_DATA", one record per file or folder under its full path. A game
// running in another tab is not looked for: its next write puts its own files back.
var ChocoSaves = (function () {
  'use strict';
  var DB = '/user', DB_VERSION = 21, STORE = 'FILE_DATA';
  var DIR_MODE = 16895, FILE_MODE = 33206; // 040777, 0100666
  var utf8 = new TextEncoder();

  function crc32(bytes) {
    var c = ~0;
    for (var i = 0; i < bytes.length; i++) {
      c ^= bytes[i];
      for (var k = 0; k < 8; k++) c = (c >>> 1) ^ (0xEDB88320 & -(c & 1));
    }
    return ~c >>> 0;
  }

  // Little-endian records: fields are [width, value] pairs.
  function record(fields) {
    var bytes = [];
    fields.forEach(function (f) {
      for (var i = 0; i < f[0]; i++) bytes.push((f[1] >>> (8 * i)) & 255);
    });
    return new Uint8Array(bytes);
  }

  // files: {path: Uint8Array}. Stored uncompressed: saves are small.
  function zip(files, when) {
    var d = when || new Date();
    var time = (d.getHours() << 11) | (d.getMinutes() << 5) | (d.getSeconds() >> 1);
    var date = ((d.getFullYear() - 1980) << 9) | ((d.getMonth() + 1) << 5) | d.getDate();
    var body = [], directory = [], offset = 0, directorySize = 0;
    var paths = Object.keys(files).sort();
    paths.forEach(function (path) {
      var name = utf8.encode(path), data = files[path], crc = crc32(data);
      // version needed, flags (UTF-8 names), method, time, date, crc, sizes, name and extra lengths
      var common = [[2, 20], [2, 0x800], [2, 0], [2, time], [2, date], [4, crc], [4, data.length], [4, data.length],
                    [2, name.length], [2, 0]];
      var local = record([[4, 0x04034b50]].concat(common));
      var central = record([[4, 0x02014b50], [2, 20]].concat(common, [[2, 0], [2, 0], [2, 0], [4, 0], [4, offset]]));
      body.push(local, name, data);
      directory.push(central, name);
      offset += local.length + name.length + data.length;
      directorySize += central.length + name.length;
    });
    var end = record([[4, 0x06054b50], [2, 0], [2, 0], [2, paths.length], [2, paths.length], [4, directorySize],
                      [4, offset], [2, 0]]);
    var parts = body.concat(directory, [end]);
    var out = new Uint8Array(offset + directorySize + end.length), at = 0;
    parts.forEach(function (p) { out.set(p, at); at += p.length; });
    return out;
  }

  function inflate(data) {
    var stream = new Blob([data]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
    return new Response(stream).arrayBuffer().then(function (b) { return new Uint8Array(b); });
  }

  // Resolves to {path: Uint8Array}; folder entries are dropped. Stored and deflated entries (what archivers write).
  function unzip(bytes) {
    return new Promise(function (resolve) {
      var view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
      var end = bytes.length - 22;
      while (end >= 0 && view.getUint32(end, true) !== 0x06054b50) end--;
      if (end < 0) throw new Error('not a zip file');
      var count = view.getUint16(end + 10, true), at = view.getUint32(end + 16, true);
      var paths = [], contents = [];
      for (var i = 0; i < count; i++) {
        if (view.getUint32(at, true) !== 0x02014b50) throw new Error('damaged zip file');
        var flags = view.getUint16(at + 8, true), method = view.getUint16(at + 10, true);
        var crc = view.getUint32(at + 16, true), packed = view.getUint32(at + 20, true);
        var nameLength = view.getUint16(at + 28, true), local = view.getUint32(at + 42, true);
        var path = new TextDecoder().decode(bytes.subarray(at + 46, at + 46 + nameLength)).replace(/\\/g, '/');
        at += 46 + nameLength + view.getUint16(at + 30, true) + view.getUint16(at + 32, true);
        if (path.endsWith('/')) continue;
        if (flags & 1) throw new Error('the zip file is encrypted');
        if (method !== 0 && method !== 8) throw new Error('unsupported zip compression');
        var start = local + 30 + view.getUint16(local + 26, true) + view.getUint16(local + 28, true);
        var data = bytes.slice(start, start + packed);
        paths.push(path);
        contents.push((method === 8 ? inflate(data) : Promise.resolve(data)).then(check.bind(null, crc, path)));
      }
      resolve(Promise.all(contents).then(function (all) {
        var files = {};
        paths.forEach(function (p, n) { files[p] = all[n]; });
        return files;
      }));
    });
  }

  function check(crc, path, data) {
    if (crc32(data) !== crc) throw new Error('damaged zip file (' + path + ')');
    return data;
  }

  // The user folder inside an unpacked zip: its root, or the one folder holding users.txt (a zipped folder). What
  // archivers and file managers add is left out. Returns {files, players}.
  function userFolder(unpacked) {
    var paths = Object.keys(unpacked).filter(function (p) {
      return !p.split('/').some(function (s) { return s === '__MACOSX' || s === '.DS_Store' || s === 'Thumbs.db'; });
    });
    var indexes = paths.filter(function (p) { return /(^|\/)users\.txt$/.test(p); });
    var depth = function (p) { return p.split('/').length; };
    var top = Math.min.apply(null, indexes.map(depth));
    indexes = indexes.filter(function (p) { return depth(p) === top; });
    if (indexes.length !== 1) throw new Error(indexes.length ? 'more than one game folder in the zip' : 'no users.txt in the zip');
    var lines = new TextDecoder().decode(unpacked[indexes[0]]).split(/\r?\n/);
    if (lines[0] !== 'choco3-users 1') throw new Error('users.txt is not an OpenConche player list');
    var prefix = indexes[0].slice(0, -'users.txt'.length), files = {};
    paths.forEach(function (p) {
      if (!p.startsWith(prefix)) return;
      var rel = p.slice(prefix.length);
      if (rel.split('/').some(function (s) { return s === '' || s === '.' || s === '..'; }))
        throw new Error('bad file name in the zip: ' + p);
      files[rel] = unpacked[p];
    });
    // "folder<TAB>name" lines, the name with %XX escapes.
    var players = lines.slice(2).filter(function (l) { return l.indexOf('\t') >= 0; }).map(function (l) {
      var name = l.slice(l.indexOf('\t') + 1);
      try { return decodeURIComponent(name); } catch (e) { return name; }
    });
    return { files: files, players: players };
  }

  // Runs work(store) in one transaction and resolves with what it returned once that has committed.
  function transact(mode, work) {
    return new Promise(function (resolve, reject) {
      var open = indexedDB.open(DB, DB_VERSION);
      open.onupgradeneeded = function () { // no game has run here yet: as IDBFS creates it
        var db = open.result;
        var store = db.objectStoreNames.contains(STORE) ? open.transaction.objectStore(STORE) : db.createObjectStore(STORE);
        if (!store.indexNames.contains('timestamp')) store.createIndex('timestamp', 'timestamp', { unique: false });
      };
      open.onerror = function () { reject(open.error); };
      open.onsuccess = function () {
        var db = open.result, result;
        var transaction = db.transaction([STORE], mode);
        transaction.oncomplete = function () { db.close(); resolve(result); };
        transaction.onabort = function () { db.close(); reject(transaction.error); };
        result = work(transaction.objectStore(STORE));
      };
    });
  }

  function below(game) { return IDBKeyRange.bound(DB + '/' + game + '/', DB + '/' + game + '/￿'); }

  // The game's files as {path: Uint8Array}, empty when it has none.
  function read(game) {
    return transact('readonly', function (store) {
      var files = {}, skip = (DB + '/' + game + '/').length;
      store.openCursor(below(game)).onsuccess = function (e) {
        var cursor = e.target.result;
        if (!cursor) return;
        var c = cursor.value.contents, path = String(cursor.key).slice(skip);
        if (c && !path.endsWith('.tmp')) files[path] = new Uint8Array(c.buffer, c.byteOffset, c.byteLength);
        cursor.continue();
      };
      return files;
    });
  }

  // Replaces the game's folder with these files.
  function write(game, files) {
    return transact('readwrite', function (store) {
      var now = new Date(), root = DB + '/' + game, folders = {};
      store.delete(below(game));
      folders[root] = true;
      Object.keys(files).forEach(function (path) {
        var parts = path.split('/');
        for (var i = 1; i < parts.length; i++) folders[root + '/' + parts.slice(0, i).join('/')] = true;
        store.put({ timestamp: now, mode: FILE_MODE, contents: files[path] }, root + '/' + path);
      });
      Object.keys(folders).forEach(function (f) { store.put({ timestamp: now, mode: DIR_MODE }, f); });
    });
  }

  function download(game) {
    return read(game).then(function (files) {
      if (!files['users.txt']) { alert('There are no saves for this game here yet.'); return; }
      var a = document.createElement('a');
      a.href = URL.createObjectURL(new Blob([zip(files)], { type: 'application/zip' }));
      a.download = 'openconche-' + game + '-saves.zip';
      document.body.appendChild(a);
      a.click();
      a.remove();
      setTimeout(function () { URL.revokeObjectURL(a.href); }, 60000);
    }).catch(function (e) { alert('Cannot download the saves: ' + e.message); });
  }

  function upload(game, title, file) {
    return file.arrayBuffer().then(function (b) { return unzip(new Uint8Array(b)); }).then(function (unpacked) {
      var folder = userFolder(unpacked);
      if (!confirm('Replace all saves of ' + title + ' here with those in ' + file.name + '?\n\nPlayers: ' +
                   (folder.players.join(', ') || 'none'))) return;
      return write(game, folder.files).then(function () { alert('Saves uploaded.'); });
    }).catch(function (e) { alert('Cannot upload the saves: ' + e.message); });
  }

  return { zip: zip, unzip: unzip, userFolder: userFolder, read: read, write: write, download: download, upload: upload };
})();
