import { readFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

import { defineConfig } from 'vite';
import preact from '@preact/preset-vite';

const requireFrameworkDependency = createRequire(new URL('./package.json', import.meta.url));
const preactAliases = {
    'preact/hooks': requireFrameworkDependency.resolve('preact/hooks'),
    // the development server (preact preset) also imports preact/devtools and preact/debug
    'preact/devtools': requireFrameworkDependency.resolve('preact/devtools'),
    'preact/debug': requireFrameworkDependency.resolve('preact/debug'),
    'preact/jsx-runtime': requireFrameworkDependency.resolve('preact/jsx-runtime'),
    'preact/jsx-dev-runtime': requireFrameworkDependency.resolve('preact/jsx-dev-runtime'),
    preact: requireFrameworkDependency.resolve('preact')
};
const jsDirectory = fileURLToPath(new URL('.', import.meta.url));
const frameworkDirectory = resolve(jsDirectory, '..');
const sourceDirectory = process.env.APP_SOURCE_DIRECTORY || jsDirectory;
const distributionDirectory = process.env.APP_DIST_DIRECTORY;
const mainFile = process.env.APP_MAIN_FILE;
const indexFile = process.env.APP_INDEX_FILE || resolve(jsDirectory, 'index.html');
const styleFile = process.env.APP_STYLE_FILE || resolve(jsDirectory, 'style.css');
// development server only: the backend that receives /api requests
const backendTarget = process.env.APP_BACKEND_TARGET;
const componentDirectories = readComponentDirectories(process.env.APP_COMPONENT_DIRECTORIES_FILE);
const componentAliases = Object.fromEntries(Object.entries(componentDirectories)
    .map(([name, directory]) => [`@components/${name}`, directory]));
if (!distributionDirectory) {
    throw Error('APP_DIST_DIRECTORY is required');
}

export default defineConfig(({ command, mode }) => ({
    root: mode === 'test' ? process.env.APP_COMPONENT_DIRECTORY : sourceDirectory,
    plugins: [preact()],
    resolve: {
        alias: {
            '@app-framework': jsDirectory,
            '@app-style': styleFile,
            ...componentAliases,
            ...preactAliases
        }
    },
    server: {
        proxy: backendTarget ? { '/api': { target: backendTarget, changeOrigin: true } } : undefined,
        fs: { allow: [jsDirectory, frameworkDirectory, sourceDirectory, mainFile && resolve(mainFile, '..'),
            ...Object.values(componentDirectories), process.env.APP_COMPONENT_DIRECTORY].filter(Boolean) }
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

// file: JSON object {componentName: componentDirectory}, written by app_frontend()
function readComponentDirectories(file) {
    if (!file) {
        return {};
    }
    return JSON.parse(readFileSync(file, 'utf8'));
}
