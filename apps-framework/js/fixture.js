import { mkdtempSync, mkdirSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawn } from 'node:child_process';
import { once } from 'node:events';

export async function fixture(component) {
    const root = mkdtempSync(join(tmpdir(), 'viewer-'));
    mkdirSync(join(root, 'sub'));
    writeFileSync(join(root, 'note.txt'), 'hello');
    if (component === 'viewer') {
        writeFileSync(join(root, 'compact.json'), '{"key":"value"}');
        writeFileSync(join(root, 'formatted.json'), '{\n  "key": "value"\n}\n');
        writeFileSync(join(root, 'unknown.data'), 'unknown text');
    }
    const png = Buffer.from(
        'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jRZkAAAAASUVORK5CYII=',
        'base64'
    );
    for (const name of ['a.png', 'b.png']) {
        writeFileSync(join(root, name), png);
    }
    writeFileSync(join(root, 'frames.references.jlist'),
        JSON.stringify(['detection_range', 'frame-1', {score: 0.9, originalsPath: join(root, 'sub')}, [['sub', 'a.png', 'b.png']]]) + '\n');
    writeFileSync(join(root, 'frames.details.jlist'),
        '{"type":"detection_range_details","key":"frame-1","lines":[{"n":1,"objN":7,"line":"7/3/5, pos[50+-10 50+-8]"}]}\n');
    const port = component === 'files' ? 18081 : 18082;
    const base = `http://127.0.0.1:${port}`;
    const executable = process.env.APP_EXECUTABLE || resolve('../_build/apps', component, `app_${component}`);
    const distributionDirectory = process.env.APP_DIST_DIRECTORY || resolve('../_build/apps-dist', component);
    const serverProcess = spawn(executable, [
        root, distributionDirectory, String(port)
    ], { stdio: 'ignore' });
    let failure;
    serverProcess.on('error', error => { failure = error; });
    try {
        for (let i = 0; i < 50; i++) {
            if (failure || serverProcess.exitCode !== null) {
                throw failure || Error('Server exited');
            }
            try {
                if ((await fetch(base)).ok) {
                    return { base, close, png, root };
                }
            } catch {}
            await new Promise(resolve => setTimeout(resolve, 100));
        }
        throw Error('Server unavailable');
    } catch (error) {
        await close();
        throw error;
    }

    async function close() {
        if (serverProcess.pid && serverProcess.exitCode === null && serverProcess.signalCode === null) {
            serverProcess.kill();
            await once(serverProcess, 'exit');
        }
        rmSync(root, { recursive: true, force: true });
    }
}
