import { mkdtempSync, mkdirSync, writeFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, resolve } from 'node:path';
import { spawn } from 'node:child_process';
import { once } from 'node:events';

// Starts the application backend (APP_EXECUTABLE) on a temporary root directory.
// options.files: {relativePath: content} — the root content (a path ending with "/" is a directory);
// without it the root gets the default test files. options.port: the backend port.
export async function fixture(component, options = {}) {
    const root = mkdtempSync(join(tmpdir(), 'app-fixture-'));
    const png = Buffer.from(
        'iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jRZkAAAAASUVORK5CYII=',
        'base64'
    );
    if (options.files) {
        writeFixtureFiles(root, options.files);
    } else {
        writeDefaultFiles(root, component, png);
    }
    const port = options.port || (component === 'files' ? 18081 : 18082);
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

function writeFixtureFiles(root, files) {
    for (const [path, content] of Object.entries(files)) {
        if (path.endsWith('/')) {
            mkdirSync(join(root, path), { recursive: true });
            continue;
        }
        mkdirSync(dirname(join(root, path)), { recursive: true });
        writeFileSync(join(root, path), content);
    }
}

function writeDefaultFiles(root, component, png) {
    mkdirSync(join(root, 'sub'));
    writeFileSync(join(root, 'note.txt'), 'hello');
    if (component === 'viewer') {
        writeFileSync(join(root, 'compact.json'), '{"key":"value"}');
        writeFileSync(join(root, 'formatted.json'), '{\n  "key": "value"\n}\n');
        writeFileSync(join(root, 'unknown.data'), 'unknown text');
    }
    for (const name of ['a.png', 'b.png']) {
        writeFileSync(join(root, name), png);
    }
    writeFileSync(join(root, 'frames.references.jlist'),
        JSON.stringify(['detection_range', 'frame-1', {score: 0.9, originalsPath: join(root, 'sub')}, [['sub', 'a.png', 'b.png']]]) + '\n');
    writeFileSync(join(root, 'frames.details.jlist'),
        '{"type":"detection_range_details","key":"frame-1","lines":[{"n":1,"objN":7,"line":"7/3/5, pos[50+-10 50+-8]"}]}\n');
}
