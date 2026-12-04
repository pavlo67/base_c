import { createRequire } from 'node:module';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

import { defineConfig } from 'vite';
import preact from '@preact/preset-vite';

const requireFrameworkDependency = createRequire(new URL('./package.json', import.meta.url));
const preactAliases = {
    'preact/hooks': requireFrameworkDependency.resolve('preact/hooks'),
    'preact/jsx-runtime': requireFrameworkDependency.resolve('preact/jsx-runtime'),
    'preact/jsx-dev-runtime': requireFrameworkDependency.resolve('preact/jsx-dev-runtime'),
    preact: requireFrameworkDependency.resolve('preact')
};
const jsDirectory = fileURLToPath(new URL('.', import.meta.url));
const frameworkDirectory = resolve(jsDirectory, '..');
const componentsModule = process.env.APP_COMPONENTS_MODULE || resolve(jsDirectory, 'test-components.jsx');
const sourceDirectory = process.env.APP_SOURCE_DIRECTORY || jsDirectory;
const distributionDirectory = process.env.APP_DIST_DIRECTORY;
const mainFile = process.env.APP_MAIN_FILE || resolve(jsDirectory, 'main.jsx');
const indexFile = process.env.APP_INDEX_FILE || resolve(jsDirectory, 'index.html');
const styleFile = process.env.APP_STYLE_FILE || resolve(jsDirectory, 'style.css');
const shell = process.env.APP_SHELL || 'single-panel';
if (!distributionDirectory) {
    throw Error('APP_DIST_DIRECTORY is required');
}

export default defineConfig(({ command, mode }) => ({
    root: mode === 'test' ? process.env.APP_COMPONENT_DIRECTORY : sourceDirectory,
    plugins: [preact()],
    resolve: {
        alias: {
            '@app-components': componentsModule,
            '@app-shell': resolve(jsDirectory, 'shells', shell),
            '@app-style': styleFile,
            ...preactAliases
        }
    },
    server: {
        fs: { allow: [jsDirectory, frameworkDirectory, resolve(componentsModule, '..'), process.env.APP_COMPONENT_DIRECTORY].filter(Boolean) }
    },
    build: {
        outDir: distributionDirectory,
        emptyOutDir: true,
        rollupOptions: { input: indexFile }
    },
    test: {
        include: ['contract.test.js'],
        environment: 'node'
    }
}));
