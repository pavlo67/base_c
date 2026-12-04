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
    expect(data.entries.map(entry => entry.name)).toEqual([
        'sub', 'a.png', 'b.png', 'frames.details.jlist', 'frames.references.jlist', 'note.txt'
    ]);
    expect((await api('list', { path: 'sub' })).entries).toEqual([]);
});

it('lists Reference records from a references file', async () => {
    const data = await api('references', { path: 'frames.references.jlist' });
    expect(data.entries).toMatchObject([{
        name: 'frame-1',
        type: 'detection_frame',
        refs: [{baseRef: '001/scenes_txt_img', refStart: '00111.jpg', refFinish: '00125.jpg'}]
    }]);
    expect(data.entries[0].info).toContain('"score"');
});

it('loads selected Reference details separately', async () => {
    const data = await api('reference-details', { path: 'frames.references.jlist', key: 'frame-1' });
    expect(data.lines).toEqual([[1, 7, '7/3/5, pos[50+-10 50+-8]']]);
});
