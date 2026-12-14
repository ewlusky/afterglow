// AFTERGLOW for iPad's offline copy: the page works without a network once it has loaded. Network first, so a new test
// build arrives as soon as the iPad is online; the cache is only the fallback.
// SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
const C = 'afterglow-v3';
self.addEventListener('install', () => self.skipWaiting());
self.addEventListener('activate', (e) => e.waitUntil(self.clients.claim()));
self.addEventListener('fetch', (e) => {
  if (e.request.method !== 'GET' || new URL(e.request.url).origin !== location.origin) return;
  e.respondWith(fetch(e.request).then((r) => { if (r.ok) { const cp = r.clone(); caches.open(C).then((c) => c.put(e.request, cp)); } return r; })
    .catch(() => caches.match(e.request, { ignoreSearch: true })));
});
