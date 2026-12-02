import { beforeAll, afterAll, it, expect } from 'vitest';
import { fixture } from '../../apps-framework/js/fixture.js';
import { client } from '../../apps-framework/js/testing.js';

let f, api;
beforeAll(async () => {
    f = await fixture('images');
    api = client(new URL('./contract.yaml', import.meta.url), f.base);
}, 10000);

afterAll(async () => {
    await f?.close();
});

it('rejects traversal', async () => {
    const response = await fetch(f.base + '/api/images/list?path=..');
    expect(response.status).toBe(400);
    expect(await response.json()).toMatchObject({ code: 'INVALID_PATH' });
});

it('lists images and returns bytes', async () => {
    expect((await api('list')).images).toEqual(['a.png', 'b.png']);
    expect(await api('content', { path: 'a.png' })).toEqual(new Uint8Array(f.png));
});
