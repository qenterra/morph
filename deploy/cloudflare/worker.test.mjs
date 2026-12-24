import { strict as assert } from 'node:assert';
import { test } from 'node:test';
import worker from './worker.mjs';

const visit = (path, init) => worker.fetch(new Request('https://qenterra.com' + path, init));
const substituteOrigin = (t, response) => t.mock.method(globalThis, 'fetch', async () => response);

test('the bare route stays on the product domain and keeps its query', async () => {
  const response = await visit('/morph?ref=home');
  assert.equal(response.status, 308);
  assert.equal(response.headers.get('location'), 'https://qenterra.com/morph/?ref=home');
});

test('other hosts and similarly named products are outside the route', async () => {
  for (const path of ['/', '/elements/', '/morphine']) {
    assert.equal((await visit(path)).status, 404);
  }
  assert.equal((await worker.fetch(new Request('https://example.test/morph/'))).status, 404);
});

test('uploads and non-read operations never contact the origin', async t => {
  const origin = substituteOrigin(t, new Response());
  const response = await visit('/morph/', { method: 'POST', body: 'private' });
  assert.equal(response.status, 405);
  assert.equal(origin.mock.callCount(), 0);
});

test('assets come only from the fixed origin without authentication or private queries', async t => {
  const origin = substituteOrigin(t, new Response('asset', {
    headers: { 'set-cookie': 'placeholder', 'content-security-policy': "default-src 'self'" },
  }));
  const response = await visit('/morph/app.js?private=example', {
    headers: { authorization: 'placeholder', cookie: 'placeholder', range: 'bytes=0-8' },
  });
  const [url, init] = origin.mock.calls[0].arguments;
  assert.equal(url, 'https://qenterra.github.io/morph/app.js');
  assert.equal(init.redirect, 'manual');
  assert.equal(init.cache, 'no-store');
  assert.equal(response.headers.get('cache-control'), 'no-cache');
  assert.deepEqual([...init.headers], [['range', 'bytes=0-8']]);
  assert.equal(response.headers.get('content-security-policy'), "default-src 'self'");
  assert.equal(response.headers.get('set-cookie'), null);
  assert.equal(await response.text(), 'asset');
});

test('origin redirects cannot expose a different host or project', async t => {
  const origin = substituteOrigin(t, new Response());
  for (const location of ['https://example.test/morph/dir/', 'https://qenterra.github.io/elsewhere/']) {
    origin.mock.mockImplementation(async () => Response.redirect(location, 301));
    assert.equal((await visit('/morph/dir')).status, 502);
  }
  origin.mock.mockImplementation(async () => Response.redirect('https://qenterra.github.io/morph/dir/', 301));
  assert.equal((await visit('/morph/dir')).headers.get('location'), 'https://qenterra.com/morph/dir/');
});

test('HEAD and conditional reads survive; network failures expose no details', async t => {
  const origin = substituteOrigin(t, new Response(null, { status: 304 }));
  assert.equal((await visit('/morph/app.js', { method: 'HEAD' })).status, 304);
  assert.equal(origin.mock.calls[0].arguments[1].method, 'HEAD');
  origin.mock.mockImplementation(async () => { throw new Error('test failure'); });
  const response = await visit('/morph/');
  assert.equal(response.status, 502);
  assert.equal(await response.text(), '');
});

test('new artwork does not inherit a cached negative response', async t => {
  const origin = substituteOrigin(t, new Response(null, { status: 404, headers: { 'cache-control': 'max-age=14400' } }));
  const missing = await visit('/morph/assets/new.png');
  assert.equal(origin.mock.calls[0].arguments[1].cache, 'no-store');
  assert.equal(missing.status, 404);
  assert.equal(missing.headers.get('cache-control'), 'no-store');
  origin.mock.mockImplementation(async () => new Response(null, { headers: { 'cache-control': 'max-age=600' } }));
  const published = await visit('/morph/assets/new.png');
  assert.equal(published.status, 200);
  assert.equal(published.headers.get('cache-control'), 'max-age=600');
});
