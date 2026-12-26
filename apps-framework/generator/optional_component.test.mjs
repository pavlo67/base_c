import { existsSync, mkdtempSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { describe, expect, it } from 'vitest';

const generator = resolve(import.meta.dirname, 'generate.mjs');
const manifest = 'backend: cpp\nfrontend: preact\nport: 8080\ncomponents:\n  - available\n  - name: missing\n    directory: ../external\n    optional: true\n';

describe('optional application components', () => {
    it('passes an unavailable optional external component to the frontend as missing', () => {
        const directory = mkdtempSync(join(tmpdir(), 'app-generator-'));
        try {
            const applicationDirectory = prepareApplication(directory, manifest);
            writeFileSync(join(applicationDirectory, 'main.jsx'), '');
            const result = runGenerator(directory, applicationDirectory);
            expect(result.status).toBe(0);
            const cmake = readFileSync(join(applicationDirectory, '_generated', 'app.cmake'), 'utf8');
            expect(cmake).toContain('COMPONENTS available\n');
            expect(cmake).toContain('MISSING_COMPONENTS missing');
        } finally {
            rmSync(directory, {recursive: true, force: true});
        }
    });

    it('rejects an application without main.jsx', () => {
        const directory = mkdtempSync(join(tmpdir(), 'app-generator-'));
        try {
            const applicationDirectory = prepareApplication(directory, manifest);
            const result = runGenerator(directory, applicationDirectory);
            expect(result.status).not.toBe(0);
            expect(result.stderr).toContain('Missing application frontend entry');
        } finally {
            rmSync(directory, {recursive: true, force: true});
        }
    });
});

describe('frontend-only applications', () => {
    it('generates only app.cmake without app_backend for an external backend', () => {
        const directory = mkdtempSync(join(tmpdir(), 'app-generator-'));
        try {
            const applicationDirectory = prepareApplication(directory, 'backend: external\nfrontend: preact\ncomponents:\n  - external\n');
            writeFileSync(join(applicationDirectory, 'main.jsx'), '');
            mkdirSync(join(directory, 'components', 'external'));
            writeFileSync(join(directory, 'components', 'external', 'component.yaml'),
                'backend: external\nfrontend:\n  controller: controller.js\n  view: view.jsx\n');
            const result = runGenerator(directory, applicationDirectory);
            expect(result.status, result.stderr).toBe(0);
            expect(existsSync(join(applicationDirectory, '_generated', 'main.cpp'))).toBe(false);
            const cmake = readFileSync(join(applicationDirectory, '_generated', 'app.cmake'), 'utf8');
            expect(cmake).not.toContain('app_backend');
            expect(cmake).toContain('COMPONENTS external\n');
        } finally {
            rmSync(directory, {recursive: true, force: true});
        }
    });

    it('rejects a component with its own backend', () => {
        const directory = mkdtempSync(join(tmpdir(), 'app-generator-'));
        try {
            const applicationDirectory = prepareApplication(directory, 'backend: external\nfrontend: preact\ncomponents:\n  - available\n');
            writeFileSync(join(applicationDirectory, 'main.jsx'), '');
            const result = runGenerator(directory, applicationDirectory);
            expect(result.status).not.toBe(0);
            expect(result.stderr).toContain('has its own backend');
        } finally {
            rmSync(directory, {recursive: true, force: true});
        }
    });
});

describe('listening address', () => {
    it('writes the manifest host, loopback by default, and the applications directory Makefile call', () => {
        const directory = mkdtempSync(join(tmpdir(), 'app-generator-'));
        try {
            const applicationDirectory = prepareApplication(directory, manifest);
            writeFileSync(join(applicationDirectory, 'main.jsx'), '');
            expect(runGenerator(directory, applicationDirectory).status).toBe(0);
            expect(readFileSync(join(applicationDirectory, '_generated', 'main.cpp'), 'utf8'))
                .toContain('static constexpr const char* HOST = "127.0.0.1";');
            expect(readFileSync(join(applicationDirectory, 'make_and_install'), 'utf8'))
                .toContain(`APPS_DIR="${directory}"`);
            writeFileSync(join(applicationDirectory, 'app.yaml'), `${manifest}host: 0.0.0.0\n`);
            expect(runGenerator(directory, applicationDirectory).status).toBe(0);
            expect(readFileSync(join(applicationDirectory, '_generated', 'main.cpp'), 'utf8'))
                .toContain('static constexpr const char* HOST = "0.0.0.0";');
        } finally {
            rmSync(directory, {recursive: true, force: true});
        }
    });
});

function prepareApplication(directory, manifestText) {
    const componentsDirectory = join(directory, 'components');
    const applicationDirectory = join(directory, 'app');
    mkdirSync(join(componentsDirectory, 'available'), {recursive: true});
    mkdirSync(applicationDirectory);
    writeFileSync(join(componentsDirectory, 'available', 'component.yaml'),
        'backend:\n  cpp:\n    header: model.hpp\n    register: register_available\nfrontend:\n  controller: controller.js\n  view: view.jsx\n');
    writeFileSync(join(applicationDirectory, 'app.yaml'), manifestText);
    return applicationDirectory;
}

function runGenerator(directory, applicationDirectory) {
    return spawnSync(process.execPath, [generator,
        '--manifest', join(applicationDirectory, 'app.yaml'),
        '--output', join(applicationDirectory, '_generated'),
        '--components-directory', join(directory, 'components')], {encoding: 'utf8'});
}
