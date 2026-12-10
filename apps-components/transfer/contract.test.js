import { beforeAll, afterAll, it, expect } from 'vitest';
import { existsSync, mkdirSync } from 'node:fs';
import { join } from 'node:path';
import { fixture } from '../../apps-framework/js/fixture.js';
import { post } from '../../apps-framework/js/testing.js';

const contract = new URL('./contract.yaml', import.meta.url);
let f;
beforeAll(async () => {
    f = await fixture('transfer');
    mkdirSync(join(f.root, 'target'));
}, 10000);

afterAll(async () => {
    await f?.close();
});

it('moves a file into the target directory and back', async () => {
    console.log('T: move a.png -> target');
    expect(await post(contract, f.base, 'move', {source: 'a.png', targetDirectory: 'target'})).toEqual({path: join(f.root, 'target', 'a.png')});
    expect(existsSync(join(f.root, 'a.png'))).toBe(false);
    expect(existsSync(join(f.root, 'target', 'a.png'))).toBe(true);
    console.log('T: move target/a.png -> root');
    expect(await post(contract, f.base, 'move', {source: join(f.root, 'target', 'a.png'), targetDirectory: f.root})).toEqual({path: join(f.root, 'a.png')});
    expect(existsSync(join(f.root, 'a.png'))).toBe(true);
});

it('refuses to overwrite an existing file', async () => {
    console.log('T: move a.png -> target twice');
    await post(contract, f.base, 'move', {source: 'a.png', targetDirectory: 'target'});
    await post(contract, f.base, 'move', {source: 'b.png', targetDirectory: 'target'});
    const response = await move({source: 'target/a.png', targetDirectory: '.'});
    expect(response.status).toBe(200);
    const conflict = await move({source: 'target/b.png', targetDirectory: 'target'});
    expect(conflict.status).toBe(409);
    expect((await conflict.json()).code).toBe('TARGET_EXISTS');
});

it('rejects missing files, directories as sources and invalid bodies', async () => {
    console.log('T: invalid requests');
    const missing = await move({source: 'missing.png', targetDirectory: 'target'});
    expect(missing.status).toBe(400);
    expect((await missing.json()).code).toBe('INVALID_PATH');
    const directory = await move({source: 'sub', targetDirectory: 'target'});
    expect(directory.status).toBe(400);
    const invalid = await move({source: 'note.txt'});
    expect(invalid.status).toBe(400);
    expect((await invalid.json()).code).toBe('INVALID_REQUEST');
});

async function move(body) {
    return fetch(`${f.base}/api/transfer/move`, {method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify(body)});
}
