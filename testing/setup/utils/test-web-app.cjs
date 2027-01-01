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

const assert = require('node:assert/strict');
const fs = require('node:fs/promises');
const { COPYFILE_FICLONE } = require('node:fs').constants;
const http = require('node:http');
const path = require('node:path');
const { createHash } = require('node:crypto');
const { chromium, firefox, webkit } = require('playwright');
const { unzipSync } = require('fflate');

const hash = bytes => createHash('sha256').update(bytes).digest('hex');

function emulateInstalled() {
  const media = window.matchMedia.bind(window);
  window.matchMedia = query => media(query === '(display-mode: fullscreen)' ? '(min-width: 0px)' : query);
  delete window.showDirectoryPicker;
}

async function main() {
  const [workingDirectory, binaryDirectory, browserName] = process.argv.slice(2);
  const game = path.join(workingDirectory, 'nzportable');
  const failure = path.join(workingDirectory, 'fail/web-app');
  const fixture = path.join(workingDirectory, 'web-app-content/nzp');
  const files = [];
  async function collect(directory) {
    for (const entry of await fs.readdir(path.join(game, directory), { withFileTypes: true })) {
      const relative = `${directory}/${entry.name}`;
      if (entry.isDirectory()) await collect(relative);
      else if (entry.isFile() && entry.name !== 'condebug.log') {
        const bytes = await fs.readFile(path.join(game, relative));
        files.push({ path: relative, size: bytes.length, sha256: hash(bytes) });
      }
    }
  }
  await collect('nzp');
  const manifest = {
    version: 1, files, bytes: files.reduce((total, file) => total + file.size, 0),
    maps: files.filter(file => /^nzp\/maps\/.+\.bsp$/.test(file.path)).map(file => path.basename(file.path, '.bsp')),
  };
  await fs.mkdir(failure, { recursive: true });
  await fs.mkdir(path.dirname(fixture), { recursive: true });
  await fs.rm(fixture, { recursive: true, force: true });
  await fs.cp(path.join(game, 'nzp'), fixture, { recursive: true, mode: COPYFILE_FICLONE });
  const omitted = files.find(file => file.path.startsWith('nzp/maps/') && file.path.endsWith('.bsp') && !file.path.endsWith('/ndu.bsp'));
  assert(omitted, 'Need a second map to verify directory replacement');
  await fs.unlink(path.join(fixture, omitted.path.slice(4)));
  await fs.writeFile(path.join(fixture, 'custom-content.txt'), 'custom content');
  await fs.mkdir(path.join(fixture, 'data/bank'), { recursive: true });
  await fs.writeFile(path.join(fixture, 'data/bank/imported.json'), '{}');

  let update = false;
  const server = http.createServer(async (request, response) => {
    try {
      const url = new URL(request.url, 'http://localhost');
      if (url.pathname === '/observer.html') {
        response.setHeader('Content-Type', 'text/html');
        response.end('<!doctype html><title>Worker activation observer</title>');
        return;
      }
      let relative = decodeURIComponent(url.pathname).replace(/^\/game\//, '') || 'index.html';
      if (relative.split('/').some(part => part === '..')) {
        response.writeHead(403).end();
        return;
      }
      response.setHeader('Cache-Control', 'no-store');
      if (relative === 'content/manifest.json') {
        response.setHeader('Content-Type', 'application/json');
        response.end(JSON.stringify({ ...manifest, release: update ? 2 : 1 }));
        return;
      }
      const content = relative.startsWith('content/');
      const filename = content ? path.join(game, relative.slice(8)) : path.join(binaryDirectory, relative);
      const types = { '.js': 'text/javascript', '.wasm': 'application/wasm', '.html': 'text/html', '.png': 'image/png', '.webmanifest': 'application/manifest+json' };
      response.setHeader('Content-Type', types[path.extname(filename)] || 'application/octet-stream');
      let bytes = await fs.readFile(filename);
      if (update && relative === 'service-worker.js')
        bytes = Buffer.from(bytes.toString().replace(/const shellCache = '[^']+';/, "const shellCache = 'vril-shell-update-test';"));
      response.end(bytes);
    } catch (error) { response.writeHead(404).end(String(error)); }
  });
  const profile = path.join(workingDirectory, 'web-app-profile');
  let context;
  let page;
  let deadline;
  const errors = [];
  try {
    await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
    const port = server.address().port;
    const origin = `http://127.0.0.1:${port}`;
    const url = `${origin}/game/`;
    await fs.rm(profile, { recursive: true, force: true });
    async function openContext(installedMode = false) {
      const context = await { chromium, firefox, webkit }[browserName].launchPersistentContext(profile, {
        headless: true, viewport: { width: 960, height: 540 }, acceptDownloads: true,
        ...(browserName === 'chromium' ? { args: ['--enable-unsafe-swiftshader'] } : {}),
        ...(browserName === 'firefox' ? { firefoxUserPrefs: { 'webgl.force-enabled': true } } : {}),
      });
      if (installedMode) await context.addInitScript(emulateInstalled);
      return context;
    }
    context = await openContext();
    deadline = setTimeout(() => context.close(), 600000);
    page = await context.newPage();
    page.on('pageerror', error => errors.push(String(error)));
    page.on('requestfailed', request => console.error('Request failed:', request.url(), request.failure()?.errorText));
    async function ready() {
      await page.waitForFunction(() => ['ready', 'failed'].includes(window.vrilState?.status), null, { timeout: 180000 });
      assert.equal(await page.evaluate(() => vrilState.status), 'ready', await page.locator('#status').textContent());
    }
    async function play() {
      await page.locator('#play').click();
      await page.waitForFunction(() => ['running', 'failed'].includes(window.vrilState.status), null, { timeout: 60000 });
      assert.equal(await page.evaluate(() => vrilState.status), 'running', await page.locator('#status').textContent());
      await page.waitForFunction(() => vrilState.logs.some(line => line.includes('Nazi Zombies Portable Initialized')));
    }
    await page.goto(url);
    await ready();
    const manifestResponse = await context.request.get(new URL('manifest.webmanifest', url).href);
    assert.equal((await manifestResponse.json()).display, 'fullscreen');
    assert(await page.locator('#install').isVisible());
    assert(await page.locator('#directory').isHidden());
    assert(await page.locator('#export').isHidden());
    assert.equal(await page.evaluate(() => typeof window.vril), 'undefined');
    assert.equal(await page.evaluate(() => Boolean(navigator.serviceWorker.controller)), true);
    await page.screenshot({ path: path.join(workingDirectory, 'web-app-ready.png') });
    await play();
    console.log(`[PASS] ${browserName}: download before Play and normal startup`);

    assert((await page.locator('meta[name="viewport"]').getAttribute('content')).includes('viewport-fit=cover'));
    for (const viewport of [{ width: 393, height: 852 }, { width: 852, height: 393 }]) {
      await page.setViewportSize(viewport);
      await page.waitForFunction(({ width, height }) => {
        const canvas = document.querySelector('#canvas');
        const rect = canvas.getBoundingClientRect();
        return rect.width === width && rect.height === height &&
          canvas.width === Math.floor(width * devicePixelRatio) &&
          canvas.height === Math.floor(height * devicePixelRatio);
      }, viewport);
    }
    console.log(`[PASS] ${browserName}: portrait and landscape canvas sizing`);
    await page.setViewportSize({ width: 960, height: 540 });

    // Emulate installed display mode; exercise the actual directory input used
    // by browsers without native writable directory access.
    await context.addInitScript(emulateInstalled);
    await page.reload();
    await ready();
    assert(await page.locator('#install').isHidden());
    assert(await page.locator('#directory').isVisible());
    assert(await page.locator('#export').isVisible());
    await page.screenshot({ path: path.join(workingDirectory, 'web-app-installed.png') });
    const downloadPromise = page.waitForEvent('download', { timeout: 120000 });
    await page.locator('#export').click();
    const download = await downloadPromise;
    const zipPath = path.join(workingDirectory, 'web-app-export.zip');
    await download.saveAs(zipPath);
    const entries = unzipSync(new Uint8Array(await fs.readFile(zipPath)));
    assert.equal(Object.keys(entries).length, manifest.files.length);
    for (const file of manifest.files) assert.equal(hash(entries[file.path]), file.sha256, file.path);
    await fs.unlink(zipPath);
    await ready();
    console.log(`[PASS] ${browserName}: complete vanilla nzp ZIP export`);

    console.log(`[INFO] ${browserName}: importing nzp directory`);
    await page.locator('#content-directory').setInputFiles(fixture);
    console.log(`[INFO] ${browserName}: waiting for imported files to persist`);
    await ready();
    assert.equal(await page.evaluate(() => vrilContent.selection?.kind), 'import');
    console.log(`[INFO] ${browserName}: stopping server for offline checks`);
    // Stop the server instead of relying on browser-specific offline emulation.
    await new Promise(resolve => { server.close(resolve); server.closeAllConnections(); });
    await page.reload();
    await ready();
    await play();
    assert.equal(await page.evaluate(() => vril.FS.readFile('/game/nzp/custom-content.txt', { encoding: 'utf8' })), 'custom content');
    assert.equal(await page.evaluate(file => vril.FS.analyzePath('/game/' + file).exists, omitted.path), false);
    assert.equal(await page.evaluate(() => vril.FS.readFile('/userdata/bank/imported.json', { encoding: 'utf8' })), '{}');
    await page.evaluate(async () => {
      vril.FS.writeFile('/userdata/bank/pwa-test.json', '{"saved":true}');
      await new Promise((resolve, reject) => vril.FS.syncfs(false, error => error ? reject(error) : resolve()));
    });
    await context.close();
    context = await openContext(true);
    page = await context.newPage();
    await page.goto(url);
    await ready();
    await play();
    assert.equal(await page.evaluate(() => vril.FS.readFile('/userdata/bank/pwa-test.json', { encoding: 'utf8' })), '{"saved":true}');
    console.log(`[PASS] ${browserName}: offline reopen, complete directory replacement, and persistent saves`);

    await new Promise(resolve => server.listen(port, '127.0.0.1', resolve));
    if (browserName === 'chromium') {
      await page.addInitScript(() => {
        window.showDirectoryPicker = async options => {
          window.directoryOptions = options;
          const directory = await (await navigator.storage.getDirectory()).getDirectoryHandle('nzp', { create: true });
          const metadata = await directory.getFileHandle('.DS_Store', { create: true });
          const writer = await metadata.createWritable();
          await writer.write('OS metadata');
          await writer.close();
          return directory;
        };
      });
      await page.reload();
      await ready();
      assert(await page.locator('#export').isHidden());
      await page.locator('#directory').click();
      await ready();
      assert.equal(await page.evaluate(() => vrilContent.selection?.kind), 'directory');
      await page.reload();
      await ready();
      await page.locator('#directory').click();
      await ready();
      assert.equal(await page.evaluate(() => directoryOptions.startIn?.name), 'nzp');
      await play();
      assert.equal(await page.evaluate(() => vril.FS.analyzePath('/game/nzp/custom-content.txt').exists), false);
      assert.equal(await page.evaluate(file => vril.FS.analyzePath('/game/' + file).exists, omitted.path), true);
      console.log('[PASS] chromium: populate an empty directory, remember it, and use its complete contents');
    }

    const observer = await context.newPage();
    await observer.goto(`${origin}/observer.html`);
    await observer.evaluate(async url => {
      const registration = await navigator.serviceWorker.getRegistration(url);
      registration.addEventListener('updatefound', () => {
        window.nextWorker = registration.installing;
      }, { once: true });
    }, url);
    update = true;
    await page.evaluate(async () => (await navigator.serviceWorker.getRegistration()).update());
    await observer.waitForFunction(() => window.nextWorker && ['installed', 'activated'].includes(nextWorker.state), null, { timeout: 60000 });
    assert.equal(await page.evaluate(() => vrilContent.manifest.release), 1);
    // Keep an uncontrolled observer open while closing all game windows.
    for (const window of context.pages()) if (window !== observer) await window.close();
    page = observer;
    await page.waitForFunction(() => nextWorker.state === 'activated', null, { timeout: 60000 });
    await new Promise(resolve => { server.close(resolve); server.closeAllConnections(); });
    await page.goto(url);
    await ready();
    assert.equal(await page.evaluate(() => vrilContent.manifest.release), 2);
    assert(await page.evaluate(() => vrilContent.selection !== null));
    console.log(`[PASS] ${browserName}: updates wait for running windows and preserve selected content`);
    assert.deepEqual(errors, []);
  } catch (error) {
    if (page && !page.isClosed()) {
      await page.screenshot({ path: path.join(failure, 'page.png') }).catch(() => {});
      const state = await page.evaluate(async () => ({
        state: window.vrilState,
        status: document.querySelector('#status')?.textContent,
        hint: document.querySelector('#hint')?.textContent,
        controller: navigator.serviceWorker.controller?.scriptURL,
        storage: await navigator.storage.estimate(),
        caches: await Promise.all((await caches.keys()).map(async name => ({
          name, files: (await (await caches.open(name)).keys()).length,
        }))),
      })).catch(() => ({}));
      await fs.writeFile(path.join(failure, 'state.json'), JSON.stringify(state, null, 2));
    }
    throw error;
  } finally {
    clearTimeout(deadline);
    if (context) await context.close();
    await fs.rm(profile, { recursive: true, force: true });
    if (server.listening) await new Promise(resolve => server.close(resolve));
  }
}

main().catch(error => { console.error(error); process.exitCode = 1; });
