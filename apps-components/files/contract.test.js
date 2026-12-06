import { beforeAll, afterAll, it, expect } from 'vitest';
import { fixture } from '../../apps-framework/js/fixture.js';
import { client } from '../../apps-framework/js/testing.js';

let f, api;
beforeAll(async () => {
    f = await fixture('files');
    api = client(new URL('./contract.yaml', import.meta.url), f.base);
}, 10000);

afterAll(async () => {
    await f?.close();
});

it('accepts an absolute directory path', async () => {
    expect((await api('list', {path: f.root})).absolutePath).toBe(f.root);
});

it('lists directories first', async () => {
    const data = await api('list');
    expect(data.entries.map(entry => entry.name)).toEqual([
        'sub', 'a.png', 'b.png', 'frames.details.jlist', 'frames.references.jlist', 'note.txt'
    ]);
    expect((await api('list', { path: 'sub' })).entries).toEqual([]);
});

it('reports the unavailable path', async () => {
    const response = await fetch(`${f.base}/api/files/list?path=${encodeURIComponent('sub/missing')}`);
    expect(response.status).toBe(400);
    await expect(response.json()).resolves.toEqual({code: 'INVALID_PATH', message: 'Path unavailable: sub/missing'});
});

it('lists Reference records from a references file', async () => {
    const data = await api('references', { path: 'frames.references.jlist' });
    expect(data.entries).toMatchObject([{
        name: 'frame-1',
        type: 'detection_range',
        refs: [{baseRef: 'sub', refStart: 'a.png', refFinish: 'b.png'}]
    }]);
    expect(data.entries[0].info).toContain('"score"');
});

