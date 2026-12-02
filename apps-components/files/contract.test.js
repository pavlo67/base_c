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

it('rejects traversal', async () => {
    const response = await fetch(f.base + '/api/files/list?path=..');
    expect(response.status).toBe(400);
    expect(await response.json()).toMatchObject({ code: 'INVALID_PATH' });
});

it('lists directories first', async () => {
    const data = await api('list');
    expect(data.entries.map(entry => entry.name)).toEqual(['sub', 'a.png', 'b.png', 'note.txt']);
    expect((await api('list', { path: 'sub' })).entries).toEqual([]);
});
