/*
Copyright (C) 2026 NZ:P Team

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
*/

'use strict';

const canvas = document.querySelector('#canvas');
const statusElement = document.querySelector('#status');
const loading = document.querySelector('#loading');
const progress = document.querySelector('#progress');
const actions = document.querySelector('#actions');
const hint = document.querySelector('#hint');
const playButton = document.querySelector('#play');
const installButton = document.querySelector('#install');
const directoryButton = document.querySelector('#directory');
const exportButton = document.querySelector('#export');
const directoryInput = document.querySelector('#content-directory');
const fullscreenMode = matchMedia('(display-mode: fullscreen)');
const standaloneMode = matchMedia('(display-mode: standalone)');
const installedModes = [fullscreenMode, standaloneMode, matchMedia('(display-mode: minimal-ui)')];
const xboxBrowser = /\bXbox\b/i.test(navigator.userAgent);
const state = window.vrilState = { status: 'loading', logs: [], error: null };
const content = window.vrilContent = new GameContent(loadingAsset);
let engine;
let installPrompt;
let offlineReady = false;
let pointerLockPending = false;
let touchInput = false;

const textInput = document.createElement('input');
textInput.id = 'game-text-input';
textInput.type = 'text';
textInput.tabIndex = -1;
textInput.setAttribute('autocorrect', 'off');
textInput.autocomplete = 'off';
textInput.autocapitalize = 'off';
textInput.spellcheck = false;
textInput.enterKeyHint = 'send';
textInput.setAttribute('aria-label', 'Game text input');
textInput.style.cssText = 'position:fixed;top:0;left:0;width:1px;height:1px;padding:0;border:0;font-size:16px;opacity:0;pointer-events:none;';
document.body.append(textInput);
let textInputMode = 0;
let composingText = false;
function resizeTextInputViewport() {
  canvas.style.height = textInputMode && window.visualViewport ? `${Math.floor(visualViewport.height)}px` : '';
}
window.visualViewport?.addEventListener('resize', resizeTextInputViewport);
function updateTextInput(mode, text, limit) {
  const changed = mode !== textInputMode;
  textInputMode = mode;
  if (changed) resizeTextInputViewport();
  textInput.enterKeyHint = mode === 1 ? 'go' : 'send';
  if (!composingText && textInput.value !== text) textInput.value = text;
  textInput.maxLength = limit;
  if (!mode && document.activeElement === textInput) {
    textInput.blur();
    canvas.focus({ preventScroll: true });
  }
}
function commitTextInput() {
  if (!composingText && textInputMode) engine._Web_TextInputAction(1);
}
textInput.addEventListener('input', commitTextInput);
textInput.addEventListener('compositionstart', () => { composingText = true; });
textInput.addEventListener('compositionend', () => { composingText = false; commitTextInput(); });
for (const type of ['keydown', 'keyup', 'keypress']) textInput.addEventListener(type, event => {
  event.stopPropagation();
  if (type !== 'keydown' || event.isComposing) return;
  if (event.key === 'Enter' || event.key === 'Escape') {
    event.preventDefault();
    commitTextInput();
    engine._Web_TextInputAction(event.key === 'Enter' ? 2 : 3);
  }
});
document.addEventListener('touchend', event => {
  if (event.target !== canvas || state.status !== 'running') return;
  engine._Web_TextInputAction(0);
  if (textInputMode) textInput.focus({ preventScroll: true });
});

playButton.addEventListener('pointerdown', event => {
  touchInput = event.pointerType === 'touch' && navigator.maxTouchPoints > 0 && !xboxBrowser;
});
document.addEventListener('keydown', () => { touchInput = false; });
canvas.addEventListener('touchcancel', () => { if (engine) engine.touchCancelled = true; });

function installed() {
  return installedModes.some(mode => mode.matches) || navigator.standalone === true;
}

function log(message) {
  state.logs.push(String(message));
  console.log(message);
}

function loadingAsset(action, path, fraction) {
  if (state.status !== 'loading') return;
  if (fraction !== undefined) progress.value = fraction;
  statusElement.textContent = `Loading… ${Math.floor(progress.value * 100)}%\n${action}: ${path}`;
}

function showMessage(message) {
  textInputMode = 0;
  resizeTextInputViewport();
  textInput.blur();
  loading.hidden = false;
  canvas.hidden = true;
  actions.hidden = true;
  progress.hidden = true;
  statusElement.textContent = message;
  if (document.pointerLockElement === canvas) document.exitPointerLock();
}

function fail(error) {
  state.status = 'failed';
  state.error = String(error);
  showMessage(`Could not run the game: ${error}`);
  log(error);
}

function ready(message = '') {
  state.status = 'ready';
  progress.hidden = true;
  actions.hidden = false;
  installButton.hidden = installed();
  directoryButton.hidden = !installed();
  exportButton.hidden = !installed() || 'showDirectoryPicker' in window;
  statusElement.textContent = content.selection ? 'Content Loaded (Using overrides)' : 'Content Loaded';
  if (!message && installed()) {
    message = content.selection
      ? 'Use a fresh nzp directory after vanilla game data updates.'
      : 'showDirectoryPicker' in window
        ? 'Choose location to copy game data for local use, or import an existing directory (mods)'
        : '(example flow: export -> install user map -> import)';
  }
  hint.textContent = message || (xboxBrowser ? 'After selecting Play, hold the Menu button and choose “Use game controls” in Edge.' : '');
}

async function prepareOffline() {
  if (!navigator.serviceWorker || !window.isSecureContext) return;
  navigator.serviceWorker.addEventListener('message', event => {
    if (event.data?.type === 'content-progress' &&
        (!navigator.serviceWorker.controller || event.source === navigator.serviceWorker.controller)) {
      loadingAsset(event.data.action, event.data.path, event.data.fraction);
    }
  });
  try {
    const registration = await navigator.serviceWorker.register('service-worker.js', { updateViaCache: 'none' });
    const worker = registration.installing;
    if (!registration.active && worker) {
      await new Promise((resolve, reject) => {
        navigator.serviceWorker.ready.then(resolve, reject);
        const check = () => {
          if (worker.state === 'redundant') reject(new Error('Couldn\'t download game data!'));
        };
        worker.addEventListener('statechange', check);
        check();
      });
    } else {
      await navigator.serviceWorker.ready;
    }
    if (!navigator.serviceWorker.controller) {
      await new Promise(resolve => {
        navigator.serviceWorker.addEventListener('controllerchange', resolve, { once: true });
        if (navigator.serviceWorker.controller) resolve();
      });
    }
    offlineReady = true;
  } catch (error) {
    log(`Offline setup: ${error}`);
  }
}

async function load() {
  statusElement.textContent = 'Prepping..';
  await prepareOffline();
  await content.prepare();
  await content.restoreSelection();
  ready();
}

// some real fucked up shit until i figure out a more elegant way to communicate to
// node what vril likes
async function restoreSaves() {
  const fs = engine.FS;
  fs.mkdirTree('/userdata');
  fs.mount(engine.IDBFS, { autoPersist: true }, '/userdata');
  await new Promise((resolve, reject) => fs.syncfs(true, error => error ? reject(error) : resolve()));
  if (!fs.analyzePath('/userdata/config.cfg').exists) {
    const path = fs.analyzePath('/game/nzp/config.cfg').exists ? '/game/nzp/config.cfg' : '/game/nzp/default.cfg';
    const defaults = fs.analyzePath(path).exists ? fs.readFile(path, { encoding: 'utf8' }) : '';
    fs.writeFile('/userdata/config.cfg', defaults + '\ncl_maxfps "0"\nbind "p" "togglemenu"\n');
  }
  if (fs.analyzePath('/game/nzp/config.cfg').exists) fs.unlink('/game/nzp/config.cfg');
  fs.symlink('/userdata/config.cfg', '/game/nzp/config.cfg');
  fs.mkdirTree('/game/nzp/data');
  function preserve(source, destination) {
    if (fs.isDir(fs.stat(source).mode)) {
      fs.mkdirTree(destination);
      for (const name of fs.readdir(source).filter(name => name !== '.' && name !== '..'))
        preserve(`${source}/${name}`, `${destination}/${name}`);
      fs.rmdir(source);
    } else {
      if (!fs.analyzePath(destination).exists) fs.writeFile(destination, fs.readFile(source));
      fs.unlink(source);
    }
  }
  // grrrr.....
  for (const name of ['bank', 'locker']) {
    fs.mkdirTree(`/userdata/${name}`);
    const path = `/game/nzp/data/${name}`;
    if (fs.analyzePath(path).exists) preserve(path, `/userdata/${name}`);
    fs.symlink(`/userdata/${name}`, path);
  }
}

playButton.addEventListener('click', async () => {
  if (state.status !== 'ready') return;
  state.status = 'loading';
  actions.hidden = true;
  progress.hidden = false;
  try {
    await content.requestAccess();
  } catch (error) {
    ready(error.message);
    return;
  }
  try {
    if (standaloneMode.matches && !fullscreenMode.matches && navigator.userAgent.includes('Android'))
      document.documentElement.requestFullscreen?.().catch(() => {});
    navigator.storage?.persist?.().catch(log);

    loadingAsset('Loading', 'engine.js', 0);
    await new Promise((resolve, reject) => {
      const script = document.createElement('script');
      script.src = 'engine.js';
      script.onload = resolve;
      script.onerror = () => reject(new Error('Offline and missing required content'));
      document.body.append(script);
    });
    loadingAsset('Loading', 'engine.wasm', 0);
    engine = window.vril = await createVril({
      canvas, noInitialRun: true, touchInput, textInput, onVrilTextInput: updateTextInput,
      print: log, printErr: log, onAbort: fail, onVrilError: fail,
      onVrilQuit() {
        if (state.status === 'failed') return;
        state.status = 'exited';
        showMessage(':3');
      },
    });
    engine.FS.mkdirTree('/game');
    engine.FS.chdir('/game');
    await content.writeTo(engine.FS);
    await restoreSaves();
    start();
  } catch (error) { fail(error); }
});

function start() {
  loading.hidden = true;
  canvas.hidden = false;
  canvas.focus();
  const size = canvas.getBoundingClientRect();
  const args = ['-basedir', '/game', '-noudp', '+asset_cache', '0',
    '+vid_width', Math.max(1, Math.floor(size.width)), '+vid_height', Math.max(1, Math.floor(size.height))];
  state.status = 'running';
  try { engine.callMain(args); } catch (error) { fail(error); }
}

function installInstructions() {
  return 'In your browser’s menu, look for “Install app”, “Add to Home Screen”, or “Add to Dock” to download.';
}

window.addEventListener('beforeinstallprompt', event => {
  event.preventDefault();
  installPrompt = event;
});
for (const mode of installedModes) mode.addEventListener('change', () => { if (state.status === 'ready') ready(); });
installButton.addEventListener('click', async () => {
  if (!offlineReady) {
    hint.textContent = window.isSecureContext
      ? 'Offline setup is unavailable. Reload while online and try again.'
      : 'PWA installation requires HTTPS, or localhost for local development.';
  } else if (installPrompt) {
    const prompt = installPrompt;
    installPrompt = null;
    try { await prompt.prompt(); } catch (error) {
      log(`Installation: ${error}`);
      hint.textContent = installInstructions();
    }
  } else {
    hint.textContent = installInstructions();
  }
});

async function changeContent(operation, message = 'Content Loaded (Using overrides)') {
  if (state.status !== 'ready') return;
  state.status = 'loading';
  actions.hidden = true;
  progress.hidden = false;
  try {
    await operation();
    ready(message);
  } catch (error) {
    ready(error.name === 'AbortError' ? '' : error.message);
  }
}

directoryButton.addEventListener('click', () => {
  if ('showDirectoryPicker' in window) changeContent(() => content.loadDirectory());
  else directoryInput.click();
});
directoryInput.addEventListener('change', async () => {
  if (directoryInput.files.length) await changeContent(() => content.importDirectory(directoryInput.files));
  directoryInput.value = '';
});
exportButton.addEventListener('click', () => changeContent(async () => {
  const blob = await content.exportVanilla();
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url;
  link.download = 'nzp.zip';
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 60000);
}, 'Extract nzp.zip, install your mods into its nzp folder, then use Load Content Directory.'));

document.addEventListener('pointerlockchange', () => { pointerLockPending = false; });
document.addEventListener('pointerlockerror', () => { pointerLockPending = false; });

canvas.addEventListener('click', event => {
  if (state.status !== 'running' || textInputMode) return;
  canvas.focus();
  if (event.pointerType === 'touch') return;
  if (engine.pointerLockWanted && document.pointerLockElement !== canvas && !pointerLockPending && canvas.requestPointerLock) {
    pointerLockPending = true;
    try {
      canvas.requestPointerLock()?.catch(error => {
        pointerLockPending = false;
        log(`Mouse capture: ${error.message}`);
      });
    } catch (error) {
      pointerLockPending = false;
      log(`Mouse capture: ${error.message}`);
    }
  }
});
load().catch(fail);
