import { afterAll, beforeAll, expect, it } from 'vitest';
import { fixture } from '@app-framework/fixture.js';

// The framework part of every application backend (runApp(), mountFrontend()): health, frontend files and caching.
const LOG_PREFIX = '[server]';
const PORT = 18090;
let f;

beforeAll(async () => {
    f = await fixture('server', {port: PORT, files: {}});
    console.log(`${LOG_PREFIX} backend ${f.base}`);
}, 10000);

afterAll(async () => {
    await f?.close();
});

it('answers health with an empty uncached response', async () => {
    const response = await fetch(`${f.base}/api/health`);
    expect(response.status).toBe(200);
    expect(response.headers.get('cache-control')).toBe('no-store');
    expect(await response.text()).toBe('');
});

it('serves index.html for revalidation and hashed assets as immutable', async () => {
    const index = await fetch(`${f.base}/`);
    expect(index.status).toBe(200);
    expect(index.headers.get('cache-control')).toBe('no-cache');
    const html = await index.text();
    const asset = html.match(/src="(\/assets\/[^"]+\.js)"/)?.[1];
    console.log(`${LOG_PREFIX} index asset ${asset}`);
    expect(asset).toBeTruthy();
    const script = await fetch(`${f.base}${asset}`);
    expect(script.status).toBe(200);
    expect(script.headers.get('content-type')).toMatch(/javascript/);
    expect(script.headers.get('cache-control')).toBe('public, max-age=31536000, immutable');
});

it('answers a missing file with 404, not with index.html', async () => {
    for (const path of ['/assets/missing-0000.js', '/missing/page']) {
        console.log(`${LOG_PREFIX} GET ${path}`);
        const response = await fetch(`${f.base}${path}`);
        expect(response.status).toBe(404);
        expect(response.headers.get('cache-control')).toBe('no-cache');
        expect(await response.text()).not.toContain('<div id="app">');
    }
});
