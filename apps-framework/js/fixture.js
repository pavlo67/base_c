import { mkdtempSync, mkdirSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawn } from 'node:child_process';
import { once } from 'node:events';

export async function fixture(component) {
    const root = mkdtempSync(join(tmpdir(), 'viewer-'));
    mkdirSync(join(root, 'sub'));
    writeFileSync(join(root, 'note.txt'), 'hello');
    const png = Buffer.from(
        'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jRZkAAAAASUVORK5CYII=',
        'base64'
    );
    for (const name of ['a.png', 'b.png']) {
        writeFileSync(join(root, name), png);
    }
    const port = component === 'files' ? 18081 : 18082;
    const base = `http://127.0.0.1:${port}`;
    const buildDirectory = process.env.APP_BUILD_DIR || '../_build/apps';
    const distributionDirectory = process.env.APP_DIST_DIR || '../_build/apps-dist';
    const serverProcess = spawn(resolve(buildDirectory, component, `app_${component}`), [
        root, resolve(distributionDirectory, component), String(port)
    ], { stdio: 'ignore' });
    let failure;
    serverProcess.on('error', error => { failure = error; });
    try {
        for (let i = 0; i < 50; i++) {
            if (failure || serverProcess.exitCode !== null) {
                throw failure || Error('Server exited');
            }
            try {
                if ((await fetch(`${base}/api/${component}/list`)).ok) {
                    return { base, close, png };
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
