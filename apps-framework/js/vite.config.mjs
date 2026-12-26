import { readFileSync } from 'node:fs';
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
const sourceDirectory = process.env.APP_SOURCE_DIRECTORY || jsDirectory;
const distributionDirectory = process.env.APP_DIST_DIRECTORY;
const indexFile = process.env.APP_INDEX_FILE || resolve(jsDirectory, 'index.html');
const styleFile = process.env.APP_STYLE_FILE || resolve(jsDirectory, 'style.css');
const componentDirectories = readComponentDirectories(process.env.APP_COMPONENT_DIRECTORIES_FILE);
const componentAliases = Object.fromEntries(Object.entries(componentDirectories)
    .map(([name, directory]) => [`@components/${name}`, directory]));
if (!distributionDirectory) {
    throw Error('APP_DIST_DIRECTORY is required');
}

export default defineConfig(({ mode }) => ({
    // test: the component contract test, or APP_TEST_FILE in APP_TEST_ROOT (the framework server test)
    root: mode === 'test' ? (process.env.APP_TEST_ROOT || process.env.APP_COMPONENT_DIRECTORY) : sourceDirectory,
    plugins: [preact()],
    resolve: {
        alias: {
            '@app-framework': jsDirectory,
            '@app-style': styleFile,
            ...componentAliases,
            ...preactAliases
        }
    },
    // Vitest loads the test files through the Vite server: it reads only these directories
    server: {
        fs: { allow: [jsDirectory, process.env.APP_TEST_ROOT, process.env.APP_COMPONENT_DIRECTORY,
            ...Object.values(componentDirectories)].filter(Boolean) }
    },
    build: {
        outDir: distributionDirectory,
        emptyOutDir: true,
        rollupOptions: { input: indexFile }
    },
    test: {
        include: [process.env.APP_TEST_FILE || 'contract.test.js'],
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
