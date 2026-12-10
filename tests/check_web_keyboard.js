'use strict';
const assert = require('assert');
const fs = require('fs');
const vm = require('vm');

const html = fs.readFileSync(process.argv[2], 'utf8');
const script = /<script>([\s\S]*)<\/script>/.exec(html)[1];

let active = null;
function element() {
  const listeners = {};
  return {
    style: {}, classList: { add() {}, remove() {}, toggle() {} }, value: '', textContent: '',
    setAttribute() {}, appendChild() {},
    addEventListener(type, fn) { (listeners[type] = listeners[type] || []).push(fn); },
    fire(type, props) {
      const e = Object.assign({ prevented: false, stopPropagation() {}, preventDefault() { this.prevented = true; } }, props);
      (listeners[type] || []).forEach((fn) => fn(e));
      return e;
    },
    focus() { active = this; },
    // As a browser: losing the focus ends a composition, committing what is pending.
    blur() {
      active = null;
      if (this.pending !== undefined) {
        const data = this.pending;
        this.pending = undefined;
        this.fire('compositionend', { data });
      }
    },
  };
}
const canvas = element(), statusLine = element();
let kbd = null;
const docEvents = element(), winEvents = element();
const document = {
  addEventListener: docEvents.addEventListener,
  visibilityState: 'visible',
  body: element(),
  getElementById: (id) => (id === 'canvas' ? canvas : statusLine),
  createElement(tag) { const el = element(); if (tag === 'input') kbd = el; return el; },
  get activeElement() { return active || this.body; }, // as a browser: never null
};
let finePointer = false;
const window = { addEventListener: winEvents.addEventListener, matchMedia: () => ({ matches: finePointer }) };
const page = { window, document, URLSearchParams, location: { search: '?game=g' }, CHOCO_GAMES: [{ id: 'g', title: 'G' }], console };
vm.createContext(page);
vm.runInContext(script, page);

let calls = [];
page.Module.ccall = (name, ret, types, args) => calls.push(name.replace('choco_web_', '') + ':' + args[0]);
function expect(what, want) {
  assert.deepStrictEqual(calls, want, what);
  calls = [];
}

page.chocoTextInput(1);
assert(active === null, 'on a touch screen the focus waits for a tap');
canvas.fire('click');
assert(kbd && active === kbd, 'a click while text is wanted focuses the hidden input');

const key = (k, extra) => kbd.fire('keydown', Object.assign({ key: k, keyCode: 0, isComposing: false }, extra));
const input = (inputType, data, isComposing) => kbd.fire('input', { inputType, data, isComposing });
const start = () => { kbd.pending = ''; kbd.fire('compositionstart', { data: '' }); };
const update = (data) => { kbd.pending = data; kbd.value = data; kbd.fire('compositionupdate', { data }); };
const end = (data) => { kbd.pending = undefined; kbd.fire('compositionend', { data }); };

input('insertText', 'Z', false);
key('Backspace', { keyCode: 8 });
expect('plain typing', ['text:Z', 'key:Backspace']);

// Chrome and Edge: the last input event comes before compositionend.
key('Dead', { keyCode: 229 });
start();
update('¨');
input('insertCompositionText', '¨', true);
assert.strictEqual(kbd.value, '¨', 'the value stays while composing');
input('insertText', 'x', true);
update('ë');
input('insertCompositionText', 'ë', true);
end('ë');
expect('Chrome order', ['compose:¨', 'compose:ë', 'compose:', 'text:ë']);
assert.strictEqual(kbd.value, '');

// Firefox: another input event follows compositionend.
start();
update('é');
input('insertCompositionText', 'é', true);
end('é');
input('insertCompositionText', 'é', false);
expect('Firefox order', ['compose:é', 'compose:', 'text:é']);

// Safari: insertFromComposition, then compositionend, then the committing key as 229.
start();
update('´');
input('deleteCompositionText', null, true);
input('insertFromComposition', 'é', false);
assert.strictEqual(kbd.value, '´', 'the value stays until compositionend');
end('é');
assert(!key('Enter', { keyCode: 229 }).prevented);
expect('Safari order', ['compose:´', 'compose:', 'text:é']);

start();
update('¨');
key('Backspace', { keyCode: 229, isComposing: true });
key('Escape', { keyCode: 27, isComposing: true });
update('');
end('');
expect('cancel', ['compose:¨', 'compose:', 'compose:']);
key('Enter', { keyCode: 13 });
expect('the next Return is the game\'s', ['key:Return']);

start();
update('Zo');
canvas.fire('pointerdown');
expect('tap commits', ['compose:Zo', 'compose:', 'text:Zo']);
canvas.fire('click');
assert(active === kbd);
canvas.fire('pointerdown');
assert(active === kbd, 'with nothing pending a tap leaves the focus to the browser');

start();
update('¨');
calls = [];
page.chocoTextInput(0);
assert(active === null);
expect('text input stopped', []);

finePointer = true;
page.chocoTextInput(1);
assert(active === kbd, 'with a mouse or trackpad the input is focused without a click');

// Leaving the page: the exit save runs when the page is hidden or about to unload, once the engine is up.
calls = [];
let saved = 0;
page.Module.ccall = (name) => { calls.push(name); return saved; };
assert(!winEvents.fire('beforeunload').prevented);
expect('nothing to call before the engine is up', []);
page.Module.onRuntimeInitialized();
docEvents.fire('visibilitychange');
expect('a visible page', []);
document.visibilityState = 'hidden';
docEvents.fire('visibilitychange');
expect('hidden', ['choco_web_leaving']);
assert(!winEvents.fire('beforeunload').prevented, 'no game to save: no prompt');
saved = 1;
assert(winEvents.fire('beforeunload').prevented, 'a saved game asks to confirm');

console.log('web page bridge: ok');
