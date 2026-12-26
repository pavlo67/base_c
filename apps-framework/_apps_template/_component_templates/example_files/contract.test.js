import { afterAll, beforeAll, expect, it } from 'vitest';
import { fixture } from '@app-framework/fixture.js';
import { client } from '@app-framework/testing.js';

const LOG_PREFIX = '[example_files]';
const PORT = 18083;
let f, api;

beforeAll(async () => {
    f = await fixture('example_files', {port: PORT, files: {'empty/': '', 'sub/inner.txt': 'inner', 'note.txt': 'hello'}});
    api = client(new URL('./contract.yaml', import.meta.url), f.base);
    console.log(`${LOG_PREFIX} backend ${f.base}, root ${f.root}`);
}, 10000);

afterAll(async () => {
    await f?.close();
});

it('lists the root with directories first', async () => {
    console.log(`${LOG_PREFIX} list root`);
    const data = await api('list');
    expect(data.path).toBe('');
    expect(data.entries).toEqual([
        {name: 'empty', directory: true, size: 0},
        {name: 'sub', directory: true, size: 0},
        {name: 'note.txt', directory: false, size: 5}
    ]);
});

it('lists a subdirectory by its relative path', async () => {
    console.log(`${LOG_PREFIX} list sub`);
    const data = await api('list', {path: 'sub'});
    expect(data.path).toBe('sub');
    expect(data.entries.map(entry => entry.name)).toEqual(['inner.txt']);
});

it('rejects paths outside the root, absolute and missing paths', async () => {
    for (const path of ['..', 'sub/../..', f.root, 'missing', 'note.txt']) {
        console.log(`${LOG_PREFIX} list rejected ${path}`);
        const response = await fetch(`${f.base}/api/example_files/list?${new URLSearchParams({path})}`);
        expect(response.status).toBe(400);
        expect(await response.json()).toEqual({code: 'INVALID_PATH', message: `Path unavailable: ${path}`});
    }
});
