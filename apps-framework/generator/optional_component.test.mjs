import { mkdtempSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { describe, expect, it } from 'vitest';

const generator = resolve(import.meta.dirname, 'generate.mjs');

describe('optional application components', () => {
    it('keeps a blank two-panel slot when an optional external component is unavailable', () => {
        const directory = mkdtempSync(join(tmpdir(), 'app-generator-'));
        try {
            const componentsDirectory = join(directory, 'components');
            const applicationDirectory = join(directory, 'app');
            mkdirSync(join(componentsDirectory, 'available'), {recursive: true});
            mkdirSync(applicationDirectory);
            writeFileSync(join(componentsDirectory, 'available', 'component.yaml'),
                'backend:\n  cpp:\n    header: model.hpp\n    register: register_available\nfrontend:\n  controller: controller.js\n  view: view.jsx\n');
            writeFileSync(join(applicationDirectory, 'app.yaml'),
                'backend: cpp\nfrontend: preact\nshell: two-panels\ncomponents:\n  - available\n  - name: missing\n    directory: ../external\n    optional: true\n');
            const result = spawnSync(process.execPath, [generator,
                '--manifest', join(applicationDirectory, 'app.yaml'),
                '--output', join(applicationDirectory, '_generated'),
                '--components-directory', componentsDirectory], {encoding: 'utf8'});
            expect(result.status).toBe(0);
            const cmake = readFileSync(join(applicationDirectory, '_generated', 'app.cmake'), 'utf8');
            expect(cmake).toContain('COMPONENTS available');
            expect(cmake).toContain('SLOTS available __app_missing_component__');
        } finally {
            rmSync(directory, {recursive: true, force: true});
        }
    });
});
