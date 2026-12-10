import { beforeAll, afterAll, it, expect } from 'vitest';
import { fixture } from '../../apps-framework/js/fixture.js';
import { client } from '../../apps-framework/js/testing.js';

let f, api;
beforeAll(async () => {
    f = await fixture('viewer');
    api = client(new URL('./contract.yaml', import.meta.url), f.base);
}, 10000);

afterAll(async () => {
    await f?.close();
});

it('accepts an absolute directory path', async () => {
    expect((await api('list', {path: f.root})).absolutePath).toBe(f.root);
});

it('lists all regular files', async () => {
    expect((await api('list')).images).toEqual([
        'a.png', 'b.png', 'compact.json', 'formatted.json', 'frames.details.jlist', 'frames.references.jlist', 'note.txt', 'unknown.data'
    ]);
});

it('lists files filtered by MIME type prefix', async () => {
    expect((await api('list', {mimePrefix: 'image/'})).images).toEqual(['a.png', 'b.png']);
    expect((await api('list', {mimePrefix: 'application/json'})).images).toEqual(['compact.json', 'formatted.json']);
});

it('lists images and returns bytes', async () => {
    expect((await api('list', {mimePrefix: 'image/'})).images).toEqual(['a.png', 'b.png']);
    expect(await api('content', { path: 'a.png' })).toEqual(new Uint8Array(f.png));
});

it('returns JSON and unknown files with their expected MIME types', async () => {
    const json = await fetch(`${f.base}/api/viewer/content?path=compact.json`);
    expect(json.headers.get('content-type')).toBe('application/json');
    const unknown = await fetch(`${f.base}/api/viewer/content?path=unknown.data`);
    expect(unknown.headers.get('content-type')).toBe('application/octet-stream');
});
