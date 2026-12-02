import { createRequire } from 'node:module';
import { resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const requireFrameworkDependency = createRequire(new URL('./package.json', import.meta.url));
const { defineConfig } = requireFrameworkDependency('vite');
const preact = requireFrameworkDependency('@preact/preset-vite').default;
const preactAliases = {
    'preact/hooks': requireFrameworkDependency.resolve('preact/hooks'),
    'preact/jsx-runtime': requireFrameworkDependency.resolve('preact/jsx-runtime'),
    'preact/jsx-dev-runtime': requireFrameworkDependency.resolve('preact/jsx-dev-runtime'),
    preact: requireFrameworkDependency.resolve('preact')
};
const jsDirectory = fileURLToPath(new URL('.', import.meta.url));
const root = resolve(jsDirectory, '../..');
const frameworkDirectory = resolve(jsDirectory, '..');
const component = process.env.APP_COMPONENT || 'files';
const componentsDirectory = resolve(root, 'apps-components');
const sourceDirectory = process.env.APP_SOURCE_DIRECTORY || jsDirectory;
const distributionDirectory = process.env.APP_DIST_DIRECTORY || resolve(root, '_build', 'apps-dist', component);
const mainFile = process.env.APP_MAIN_FILE || resolve(jsDirectory, 'main.jsx');
const indexFile = process.env.APP_INDEX_FILE || resolve(jsDirectory, 'index.html');
const styleFile = process.env.APP_STYLE_FILE || resolve(jsDirectory, 'style.css');
const shell = process.env.APP_SHELL || 'single-panel';
if (!['files', 'images'].includes(component)) {
    throw Error('Unknown component');
}

export default defineConfig(({ command, mode }) => ({
    root: mode === 'test' ? componentsDirectory : sourceDirectory,
    plugins: [preact()],
    resolve: {
        alias: {
            '@app-component': resolve(componentsDirectory, component),
            '@app-shell': resolve(jsDirectory, 'shells', shell),
            '@app-style': styleFile,
            ...preactAliases
        }
    },
    server: {
        fs: { allow: [jsDirectory, componentsDirectory, frameworkDirectory] }
    },
    build: {
        outDir: distributionDirectory,
        emptyOutDir: true,
        rollupOptions: { input: indexFile }
    },
    test: {
        include: [`${component}/contract.test.js`],
        environment: 'node'
    }
}));
