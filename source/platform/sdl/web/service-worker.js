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

importScripts('content.js');

const shellCache = 'vril-shell-@BUILD_ID@';
const shellFiles = [
  './', 'index.html', 'launcher.js', 'content.js', 'engine.js', 'engine.wasm',
  'manifest.webmanifest', 'nzportable.png', 'icon-192.png', 'icon-512.png',
  'vendor/js-sha256.min.js', 'vendor/fflate.min.js', 'content/manifest.json',
];

self.addEventListener('install', event => {
  event.waitUntil((async () => {
    const cache = await caches.open(shellCache);
    await cache.addAll(shellFiles.map(file => new Request(new URL(file, self.registration.scope), { cache: 'reload' })));
    let lastReport = 0;
    const content = new GameContent((action, path, fraction) => {
      const now = Date.now();
      if (now - lastReport < 100 && fraction !== 1) return;
      lastReport = now;
      self.clients.matchAll({ type: 'window', includeUncontrolled: true }).then(clients => {
        for (const client of clients) client.postMessage({ type: 'content-progress', action, path, fraction });
      });
    });
    await content.prepare(await cache.match(new URL('content/manifest.json', self.registration.scope)));
  })());

});

self.addEventListener('activate', event => {
  event.waitUntil((async () => {
    const cache = await caches.open(shellCache);
    const manifest = await cache.match(new URL('content/manifest.json', self.registration.scope));
    const contentCache = 'vril-content-' + await contentHash(new TextEncoder().encode(await manifest.text()));
    for (const name of await caches.keys()) {
      if ((name.startsWith('vril-shell-') && name !== shellCache) ||
          (name.startsWith('vril-content-') && name !== contentCache)) await caches.delete(name);
    }
    await self.clients.claim();
  })());
});

self.addEventListener('fetch', event => {
  if (event.request.method !== 'GET') return;
  const url = new URL(event.request.url);
  if (url.origin !== self.location.origin || !url.pathname.startsWith(new URL(self.registration.scope).pathname)) return;
  event.respondWith((async () => {
    const cache = await caches.open(shellCache);
    const response = await cache.match(event.request, { ignoreSearch: event.request.mode === 'navigate' });
    if (response) return response;
    if (event.request.mode === 'navigate') return cache.match(new URL('./', self.registration.scope));
    return fetch(event.request);
  })());
});
