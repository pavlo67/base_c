import { beforeAll, afterAll, it, expect } from 'vitest';
import { fixture } from '@app-framework/fixture.js';
import { existsSync, mkdirSync, readdirSync, statSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { client, post } from '@app-framework/testing.js';

const contract = new URL('./contract.yaml', import.meta.url);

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


// the operations work in their own directory "ops" of the temporary fixture root, created after the listing tests
it('copies a file and a directory, also under a new name', async () => {
    const ops = join(f.root, 'ops');
    mkdirSync(join(ops, 'tree', 'inner'), {recursive: true});
    mkdirSync(join(ops, 'target'));
    writeFileSync(join(ops, 'tree', 'inner', 'x.txt'), 'x');
    console.log('T: copy a.png -> ops/target');
    expect(await post(contract, f.base, 'copy', {source: 'a.png', target: 'ops/target'})).toEqual({path: join(ops, 'target', 'a.png')});
    expect(existsSync(join(f.root, 'a.png'))).toBe(true);
    console.log('T: copy a.png -> ops/renamed.png');
    expect(await post(contract, f.base, 'copy', {source: 'a.png', target: join(ops, 'renamed.png')})).toEqual({path: join(ops, 'renamed.png')});
    console.log('T: copy ops/tree -> ops/target');
    await post(contract, f.base, 'copy', {source: 'ops/tree', target: 'ops/target'});
    expect(readdirSync(join(ops, 'target', 'tree', 'inner'))).toEqual(['x.txt']);
});

it('refuses existing targets and a directory into itself', async () => {
    console.log('T: copy a.png -> ops/target again');
    const conflict = await operation('copy', {source: 'a.png', target: 'ops/target'});
    expect(conflict.status).toBe(409);
    expect((await conflict.json()).code).toBe('TARGET_EXISTS');
    console.log('T: copy ops/tree -> ops/tree/inner');
    expect((await operation('copy', {source: 'ops/tree', target: 'ops/tree/inner'})).status).toBe(400);
    console.log('T: copy missing.png, copy into a missing directory');
    expect((await (await operation('copy', {source: 'missing.png', target: 'ops'})).json()).code).toBe('INVALID_PATH');
    expect((await (await operation('copy', {source: 'a.png', target: 'ops/missing/a.png'})).json()).code).toBe('INVALID_PATH');
    console.log('T: invalid body');
    expect((await (await operation('copy', {source: 'a.png'})).json()).code).toBe('INVALID_REQUEST');
});

it('moves and renames a file and a directory', async () => {
    const ops = join(f.root, 'ops');
    console.log('T: move ops/renamed.png -> ops/tree');
    expect(await post(contract, f.base, 'move', {source: 'ops/renamed.png', target: 'ops/tree'})).toEqual({path: join(ops, 'tree', 'renamed.png')});
    expect(existsSync(join(ops, 'renamed.png'))).toBe(false);
    console.log('T: move ops/tree -> ops/moved');
    await post(contract, f.base, 'move', {source: 'ops/tree', target: 'ops/moved'});
    expect(readdirSync(join(ops, 'moved')).sort()).toEqual(['inner', 'renamed.png']);
});

it('creates a directory and an empty file', async () => {
    const ops = join(f.root, 'ops');
    console.log('T: create ops/made/, ops/made.txt');
    expect(await post(contract, f.base, 'create', {directory: 'ops', name: 'made', kind: 'directory'})).toEqual({path: join(ops, 'made')});
    expect(statSync(join(ops, 'made')).isDirectory()).toBe(true);
    await post(contract, f.base, 'create', {directory: ops, name: 'made.txt', kind: 'file'});
    expect(statSync(join(ops, 'made.txt')).size).toBe(0);
    console.log('T: create existing, invalid names');
    expect((await operation('create', {directory: 'ops', name: 'made.txt', kind: 'directory'})).status).toBe(409);
    expect((await (await operation('create', {directory: 'ops', name: 'a/b', kind: 'file'})).json()).code).toBe('INVALID_NAME');
    expect((await (await operation('create', {directory: 'ops', name: '..', kind: 'file'})).json()).code).toBe('INVALID_NAME');
});

it('deletes a file and a directory with its contents, but not the application root', async () => {
    const ops = join(f.root, 'ops');
    console.log('T: delete ops/made.txt, ops/moved');
    await post(contract, f.base, 'delete', {path: 'ops/made.txt'});
    expect(existsSync(join(ops, 'made.txt'))).toBe(false);
    await post(contract, f.base, 'delete', {path: join(ops, 'moved')});
    expect(existsSync(join(ops, 'moved'))).toBe(false);
    console.log('T: delete the (temporary) application root, a missing path');
    expect((await operation('delete', {path: ''})).status).toBe(400);
    expect(existsSync(f.root)).toBe(true);
    expect((await operation('delete', {path: 'ops/missing'})).status).toBe(400);
    await post(contract, f.base, 'delete', {path: 'ops'});
});

async function operation(action, body) {
    return fetch(`${f.base}/api/files/${action}`, {method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify(body)});
}
