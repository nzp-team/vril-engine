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

let retries = 0;
async function contentResponse(url) {
  if (typeof document === 'undefined') return; // not ready

  for (let retries = 0; retries < 6; retries++) {
    const response = await fetch(url, { cache: 'no-store' });
    const status = document.querySelector("#status");
    if (response.ok) return response;

    status.textContent = `Couldn't find ${url}, retrying (${retries + 1}/6)`;
    if (retries === 5)
      throw new Error(`${url}: HTTP ${response.status}.`);
    await new Promise(resolve => setTimeout(resolve, 1000));
  }
}

async function contentHash(bytes) {
  if (!globalThis.crypto?.subtle) return sha256(bytes);
  return Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256', bytes)),
    byte => byte.toString(16).padStart(2, '0')).join('');
}

function contentURL(path) {
  return new URL(`content/${path.split('/').map(encodeURIComponent).join('/')}`, location.href).href;
}

function contentPath(path) {
  if (!path.startsWith('nzp/') || path.split('/').some(part => !part || part === '.' || part === '..'))
    throw new Error(`Invalid content path: ${path}`);
  return path;
}

function contentTransaction(transaction) {
  return new Promise((resolve, reject) => {
    transaction.oncomplete = resolve;
    transaction.onabort = () => reject(transaction.error || new Error('Content storage was interrupted.'));
  });
}

function contentRequest(request) {
  return new Promise((resolve, reject) => {
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
  });
}

async function directoryFiles(directory, prefix = 'nzp') {
  const files = [];
  for await (const entry of directory.values()) {
    const path = contentPath(`${prefix}/${entry.name}`);
    if (entry.kind === 'directory') files.push(...await directoryFiles(entry, path));
    else files.push({ path, file: await entry.getFile() });
  }
  return files;
}

function checkContentDirectory(files) {
  const paths = new Set(files.map(file => contentPath(file.path).toLowerCase()));
  const packed = [...paths].some(path => /^nzp\/pak\d+\.pak$/.test(path));
  if (!packed && (!paths.has('nzp/progs.dat') || ![...paths].some(path => /^nzp\/maps\/.+\.bsp$/.test(path))))
    throw new Error('Choose a complete nzp directory containing progs.dat and maps.');
}

class GameContent {
  constructor(report) {
    this.report = report;
    this.memory = new Map();
    this.selection = null;
  }

  async prepare(response) {
    const text = await (response || await contentResponse('content/manifest.json')).text();
    this.manifest = JSON.parse(text);
    if (this.manifest.version !== 1 || !this.manifest.files.length || !this.manifest.maps.length)
      throw new Error('No compiled game content in the manifest.');
    for (const file of this.manifest.files) contentPath(file.path);
    this.cacheName = `vril-content-${await contentHash(new TextEncoder().encode(text))}`;
    if (globalThis.caches) this.cache = await caches.open(this.cacheName);
    let downloaded = 0;
    let cursor = 0;
    await Promise.all(Array.from({ length: 8 }, async () => {
      while (cursor < this.manifest.files.length) {
        const file = this.manifest.files[cursor++];
        const url = contentURL(file.path);
        let response = await this.cache?.match(url);
        const cached = Boolean(response);
        this.report(response ? 'Loading' : 'Downloading', file.path, downloaded / this.manifest.bytes);
        if (!response) response = await contentResponse(url);
        const bytes = new Uint8Array(await response.arrayBuffer());
        this.report('Verifying', file.path, downloaded / this.manifest.bytes);
        if (bytes.length !== file.size || await contentHash(bytes) !== file.sha256) {
          await this.cache?.delete(url);
          throw new Error(`Content verification failed: ${file.path}. Close all game windows and reopen while online.`);
        }
        if (this.cache && !cached) await this.cache.put(url, new Response(bytes));
        if (!this.cache) this.memory.set(file.path, new Blob([bytes]));
        downloaded += bytes.length;
        this.report('Loading', file.path, downloaded / this.manifest.bytes);
      }
    }));
  }

  async restoreSelection() {

    try {
      const request = indexedDB.open('vril-content', 1);
      request.onupgradeneeded = () => {
        request.result.createObjectStore('settings');
      };
      this.database = await contentRequest(request);
      this.selection = await contentRequest(this.database.transaction('settings').objectStore('settings').get('selection'));
    } catch (error) {
      console.warn('Custom content storage:', error);
    }
  }

  async vanillaFile(path) {
    if (this.cache) {
      const response = await this.cache.match(contentURL(path));
      if (!response) throw new Error(`Stored content is missing: ${path}. Reload while online.`);
      return response.blob();
    }
    return this.memory.get(path);
  }

  async saveSelection(selection) {
    if (!this.database) throw new Error('Browser storage is unavailable for custom content.');
    const transaction = this.database.transaction('settings', 'readwrite');
    const complete = contentTransaction(transaction);
    transaction.objectStore('settings').put(selection, 'selection');
    await complete;
    const previous = this.selection;
    this.selection = selection;
    if (previous?.cacheName && previous.cacheName !== selection?.cacheName)
      await caches.delete(previous.cacheName).catch(error => console.warn('Old content cleanup:', error));
  }

  async loadDirectory() {
    const options = { id: 'vril-nzp', mode: 'readwrite' };
    if (this.selection?.kind === 'directory') options.startIn = this.selection.handle;
    const directory = await showDirectoryPicker(options);
    if (directory.name.toLowerCase() !== 'nzp') throw new Error('Select a directory named nzp.');
    let files = await directoryFiles(directory);
    const metadata = new Set(['.ds_store', 'desktop.ini', 'thumbs.db']);
    if (!files.some(file => !metadata.has(file.path.split('/').at(-1).toLowerCase()))) {
      let written = 0;
      for (const file of this.manifest.files) {
        this.report('Writing', file.path, written++ / this.manifest.files.length);
        const parts = file.path.split('/').slice(1);
        let parent = directory;
        for (const name of parts.slice(0, -1)) parent = await parent.getDirectoryHandle(name, { create: true });
        const handle = await parent.getFileHandle(parts.at(-1), { create: true });
        const writer = await handle.createWritable();
        await writer.write(await this.vanillaFile(file.path));
        await writer.close();
      }
      files = await directoryFiles(directory);
    }
    checkContentDirectory(files);
    await this.saveSelection({ kind: 'directory', handle: directory });
  }

  async importDirectory(input) {
    const files = Array.from(input, file => {
      const parts = file.webkitRelativePath.split('/');
      if (parts.shift().toLowerCase() !== 'nzp') throw new Error('Select a directory named nzp.');
      return { path: contentPath(`nzp/${parts.join('/')}`), file };
    });
    checkContentDirectory(files);
    if (!this.database || !globalThis.caches) throw new Error('Browser storage is unavailable for custom content.');
    const cacheName = `vril-import-${crypto.randomUUID()}`;
    const cache = await caches.open(cacheName);
    try {
      let copied = 0;
      for (const file of files) {
        this.report('Importing', file.path, copied++ / files.length);

        await cache.put(this.importURL(file.path), new Response(await file.file.arrayBuffer()));
      }
      await this.saveSelection({ kind: 'import', cacheName, paths: files.map(file => file.path) });
    } catch (error) {
      await caches.delete(cacheName);
      throw error;
    }
  }

  importURL(path) {
    return new URL(`user-content/${path.split('/').map(encodeURIComponent).join('/')}`, location.href).href;
  }

  async requestAccess() {
    if (this.selection?.kind !== 'directory') return;
    const handle = this.selection.handle;
    if (await handle.queryPermission({ mode: 'read' }) === 'granted') return;
    if (await handle.requestPermission({ mode: 'read' }) !== 'granted')
      throw new Error('Directory access was denied. Load the nzp directory again to select it.');
  }

  async files() {
    if (this.selection?.kind === 'directory') {
      const files = await directoryFiles(this.selection.handle);
      checkContentDirectory(files);
      return files;
    }
    if (this.selection?.kind === 'import') {
      const cache = await caches.open(this.selection.cacheName);
      const files = [];
      for (const path of this.selection.paths) {
        const response = await cache.match(this.importURL(path));
        if (!response) throw new Error('Stored content is missing. Load the nzp directory again.');
        files.push({ path, file: await response.blob() });
      }
      checkContentDirectory(files);
      return files;
    }
    return this.manifest.files.map(file => ({ path: file.path }));
  }

  async writeTo(fs) {

    const files = await this.files();
    let loaded = 0;
    for (const file of files) {
      this.report('Loading', file.path, loaded++ / files.length);
      fs.mkdirTree(`/game/${file.path.slice(0, file.path.lastIndexOf('/'))}`);
      const blob = file.file || await this.vanillaFile(file.path);
      fs.writeFile(`/game/${file.path}`, new Uint8Array(await blob.arrayBuffer()));
    }
  }

  async exportVanilla() {
    const chunks = [];
    let failure;
    const archive = new fflate.Zip((error, data) => {
      if (error) failure = error;
      else chunks.push(data);
    });
    let exported = 0;
    for (const file of this.manifest.files) {
      this.report('Exporting', file.path, exported++ / this.manifest.files.length);
      const entry = new fflate.ZipPassThrough(file.path);
      archive.add(entry);
      entry.push(new Uint8Array(await (await this.vanillaFile(file.path)).arrayBuffer()), true);
      if (failure) throw failure;
    }
    archive.end();
    if (failure) throw failure;
    return new Blob(chunks, { type: 'application/zip' });
  }
}
