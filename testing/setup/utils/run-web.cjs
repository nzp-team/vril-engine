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

const fs = require('node:fs/promises');
const http = require('node:http');
const path = require('node:path');
const { chromium, firefox, webkit } = require('playwright');

async function main() {
  const [seconds, workingDirectory, browserName] = process.argv.slice(2);
  const browserType = { chromium, firefox, webkit }[browserName];
  if (!browserType) throw new Error(`Unsupported browser: ${browserName}`);
  const root = path.resolve(workingDirectory, 'nzportable');
  const files = ['setup.ini'];
  async function collect(directory) {
    for (const entry of await fs.readdir(path.join(root, directory), { withFileTypes: true })) {
      const relative = `${directory}/${entry.name}`;
      if (entry.isDirectory()) await collect(relative);
      else if (entry.isFile() && entry.name !== 'condebug.log') files.push(relative);
    }
  }
  await collect('nzp');

  const server = http.createServer(async (request, response) => {
    try {
      const pathname = decodeURIComponent(new URL(request.url, 'http://localhost').pathname);
      if (pathname === '/') {
        response.setHeader('Content-Type', 'text/html');
        response.end('<!doctype html><canvas id="canvas" width="320" height="240"></canvas><script src="engine.js"></script>');
        return;
      }
      const filename = path.resolve(root, `.${pathname}`);
      if (!filename.startsWith(root + path.sep)) {
        response.writeHead(403).end();
        return;
      }
      response.setHeader('Content-Type', filename.endsWith('.wasm') ? 'application/wasm' :
        filename.endsWith('.js') ? 'text/javascript' : 'application/octet-stream');
      response.end(await fs.readFile(filename));
    } catch (error) {
      response.writeHead(404).end(String(error));
    }
  });
  let browser;
  let page;
  let failed = false;
  let deadline;
  try {
    await new Promise(resolve => server.listen(0, '127.0.0.1', resolve));
    browser = await browserType.launch({ headless: true,
      ...(browserName === 'chromium' ? { args: ['--enable-unsafe-swiftshader'] } : {}),
      ...(browserName === 'firefox' ? { firefoxUserPrefs: { 'webgl.force-enabled': true } } : {}),
    });
    page = await browser.newPage({ viewport: { width: 320, height: 240 }, deviceScaleFactor: 1 });
    deadline = setTimeout(() => {
      failed = true;
      console.error(`Browser test exceeded ${seconds} seconds.`);
      page.close().catch(console.error);
    }, Number(seconds) * 1000);
    page.on('console', message => console.log(message.text()));
    page.on('pageerror', error => console.error(error));
    await page.goto(`http://127.0.0.1:${server.address().port}/`);
    await page.evaluate(async files => {
      window.testRuntime = { done: false, error: null };
      const fail = error => { window.testRuntime.error = String(error); };
      const engine = window.testEngine = await createVril({
        canvas: document.querySelector('canvas'), noInitialRun: true,
        print: console.log, printErr: console.error,
        onAbort: fail, onVrilError: fail,
        onVrilQuit() { window.testRuntime.done = true; },
      });
      engine.FS.mkdirTree('/game');
      engine.FS.chdir('/game');
      let cursor = 0;
      await Promise.all(Array.from({ length: 8 }, async () => {
        while (cursor < files.length) {
          const file = files[cursor++];
          const response = await fetch('/' + file.split('/').map(encodeURIComponent).join('/'));
          if (!response.ok) throw new Error(`HTTP ${response.status}: ${file}`);
          const slash = file.lastIndexOf('/');
          if (slash !== -1) engine.FS.mkdirTree('/game/' + file.slice(0, slash));
          engine.FS.writeFile('/game/' + file, new Uint8Array(await response.arrayBuffer()));
        }
      }));
      engine.callMain(['-basedir', '/game', '-noudp', '-nosound', '-nocdaudio', '-fixedcanvas']);
    }, files);
    await page.waitForFunction(() => window.testRuntime.done || window.testRuntime.error,
      null, { timeout: Number(seconds) * 1000 });
    const error = await page.evaluate(() => window.testRuntime.error);
    if (error) throw new Error(error);
  } catch (error) {
    failed = true;
    console.error(error);
  } finally {
    clearTimeout(deadline);
    if (page && !page.isClosed()) {
      for (const file of ['nzp/condebug.log', 'capture.bmp']) {
        try {
          const encoded = await page.evaluate(file => {
            const fs = window.testEngine?.FS;
            if (!fs || !fs.analyzePath('/game/' + file).exists) return null;
            const bytes = fs.readFile('/game/' + file);
            let binary = '';
            for (let i = 0; i < bytes.length; i += 8192)
              binary += String.fromCharCode(...bytes.subarray(i, i + 8192));
            return btoa(binary);
          }, file);
          if (encoded !== null) await fs.writeFile(path.join(root, file), Buffer.from(encoded, 'base64'));
        } catch (error) {
          failed = true;
          console.error(`Reading ${file}:`, error);
        }
      }
    }
    if (browser) await browser.close();
    await new Promise(resolve => server.close(resolve));
  }
  if (failed) process.exitCode = 1;
}

main().catch(error => { console.error(error); process.exitCode = 1; });
