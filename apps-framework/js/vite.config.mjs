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
const jsDirectory = process.env.JS_DIR || fileURLToPath(new URL('.', import.meta.url));
const root = resolve(jsDirectory, '../..');
const frameworkDirectory = resolve(jsDirectory, '..');
const component = process.env.COMPONENT || 'files';
const componentsDirectory = process.env.COMPONENTS_DIR || resolve(root, 'apps-components');
const distributionDirectory = process.env.APP_DIST_DIR || resolve(root, '_build', 'apps-dist', component);
if (!['files', 'images'].includes(component)) {
    throw Error('Unknown component');
}

export default defineConfig(({ command, mode }) => ({
    root: mode === 'test' ? componentsDirectory : jsDirectory,
    plugins: [preact()],
    resolve: {
        alias: { '@component': resolve(componentsDirectory, component), ...preactAliases }
    },
    server: {
        fs: { allow: [jsDirectory, componentsDirectory, frameworkDirectory] }
    },
    build: { outDir: distributionDirectory },
    test: {
        include: [`${component}/contract.test.js`],
        environment: 'node'
    }
}));
