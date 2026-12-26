import { chmodSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { basename, dirname, relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const requireFrameworkDependency = createRequire(new URL('../js/package.json', import.meta.url));
const { parse } = requireFrameworkDependency('yaml');

// the listening address of a generated backend whose manifest has no host: loopback
const DEFAULT_HOST = '127.0.0.1';

const argumentsByName = readArguments(process.argv.slice(2));
const manifestPath = requireArgument(argumentsByName, '--manifest');
const outputDirectory = requireArgument(argumentsByName, '--output');
const componentDirectories = requireArguments(argumentsByName, '--components-directory');
const manifest = readManifest(manifestPath);
const componentResult = readComponents(manifest.components, componentDirectories, dirname(manifestPath));
const components = componentResult.components;

validateManifest(manifest, components, dirname(manifestPath));
writeGeneratedFiles(manifestPath, outputDirectory, components, componentResult.missingComponents, manifest);

function readArguments(argumentsList) {
    const result = new Map();
    for (let index = 0; index < argumentsList.length; index += 2) {
        const name = argumentsList[index];
        const value = argumentsList[index + 1];
        if (!value) {
            throw Error(`Missing value for ${name}`);
        }
        result.set(name, [...(result.get(name) || []), value]);
    }
    return result;
}

function requireArgument(argumentsByName, name) {
    const value = argumentsByName.get(name)?.[0];
    if (!value) {
        throw Error(`Missing ${name}`);
    }
    return resolve(value);
}

function requireArguments(argumentsByName, name) {
    const values = argumentsByName.get(name);
    if (!values || values.length === 0) {
        throw Error(`Missing ${name}`);
    }
    return values.map(value => resolve(value));
}

function readManifest(file) {
    const manifest = parse(readFileSync(file, 'utf8'));
    if (!manifest || typeof manifest !== 'object') {
        throw Error('app.yaml must contain an object');
    }
    return manifest;
}

function readComponents(definitions, directories, appDirectory) {
    if (!Array.isArray(definitions) || definitions.length === 0) {
        throw Error('components must be a non-empty list');
    }
    const components = [];
    const missingComponents = [];
    for (const definition of definitions) {
        const component = normalizeComponent(definition, appDirectory);
        const roots = component.directory ? [component.directory] : directories;
        const matchingDirectories = roots.filter(directory => existsSync(resolve(directory, component.name, 'component.yaml')));
        if (matchingDirectories.length === 0) {
            if (component.optional) {
                missingComponents.push(component.name);
                continue;
            }
            throw Error(`Unknown component: ${component.name}`);
        }
        if (matchingDirectories.length > 1) {
            throw Error(`Ambiguous component: ${component.name}`);
        }
        const directory = resolve(matchingDirectories[0], component.name);
        const descriptionPath = resolve(directory, 'component.yaml');
        components.push({ name: component.name, directory, componentRoot: matchingDirectories[0], explicitDirectory: !!component.directory,
            description: parse(readFileSync(descriptionPath, 'utf8')) });
    }
    return {components, missingComponents};
}

function normalizeComponent(definition, appDirectory) {
    if (typeof definition === 'string') {
        return { name: definition, directory: '', optional: false };
    }
    if (!definition || typeof definition !== 'object' || typeof definition.name !== 'string'
        || (definition.directory !== undefined && typeof definition.directory !== 'string')
        || (definition.optional !== undefined && typeof definition.optional !== 'boolean')) {
        throw Error('each component must be a name or an object with name, optional directory and optional boolean optional');
    }
    return {
        name: definition.name,
        directory: definition.directory ? resolve(appDirectory, definition.directory) : '',
        optional: definition.optional === true
    };
}

function validateManifest(manifest, components, appDirectory) {
    // external: a frontend-only application whose backend is another running process
    if (manifest.backend !== 'cpp' && manifest.backend !== 'external') {
        throw Error(`Unsupported backend technology: ${manifest.backend}`);
    }
    if (manifest.frontend !== 'preact') {
        throw Error(`Unsupported frontend technology: ${manifest.frontend}`);
    }
    if (manifest.backend === 'cpp' && (!Number.isInteger(manifest.port) || manifest.port < 1 || manifest.port > 65535)) {
        throw Error('port must be an integer 1..65535');
    }
    if (manifest.host !== undefined && (typeof manifest.host !== "string" || manifest.host === "")) {
        throw Error("host must be a non-empty listening address");
    }
    if (manifest.shell !== undefined) {
        throw Error('shell is not a manifest field: the application main.jsx selects its shell');
    }
    if (!existsSync(resolve(appDirectory, 'main.jsx'))) {
        throw Error(`Missing application frontend entry: ${resolve(appDirectory, 'main.jsx')}`);
    }
    if (components.length === 0) {
        throw Error('at least one component must be available');
    }
    for (const component of components) {
        if (manifest.backend === 'external') {
            if (component.description.backend !== 'external') {
                throw Error(`Component ${component.name} has its own backend: an external backend application cannot compose it`);
            }
        } else if (!component.description.backend?.cpp?.header || !component.description.backend.cpp.register) {
            throw Error(`Component ${component.name} has no C++ composition description`);
        }
        if (!component.description.frontend?.controller || !component.description.frontend?.view) {
            throw Error(`Component ${component.name} has no frontend composition description`);
        }
    }
}

function writeGeneratedFiles(manifestPath, outputDirectory, components, missingComponents, manifest) {
    const appDirectory = dirname(manifestPath);
    const appName = basename(appDirectory);
    const externalBackend = manifest.backend === 'external';
    const main = externalBackend ? '' : generatedMain(outputDirectory, components, appName, manifest.host || DEFAULT_HOST, manifest.port);
    const componentNames = components.map(component => component.name).join(' ');
    const explicitDirectories = [...new Set(components.filter(component => component.explicitDirectory)
        .map(component => component.componentRoot))];
    const componentDirectories = explicitDirectories.length
        ? `list(APPEND APP_COMPONENTS_DIRECTORIES ${explicitDirectories.map(directory => `\"${directory}\"`).join(' ')})\nlist(REMOVE_DUPLICATES APP_COMPONENTS_DIRECTORIES)\n\n`
        : '';
    const backendCmake = externalBackend ? '' : `app_backend(\n    TECHNOLOGY ${manifest.backend}\n    ENTRY \"\${CMAKE_CURRENT_LIST_DIR}/main.cpp\"\n    COMPONENTS ${componentNames}\n)\n`;
    const cmake = `${componentDirectories}${backendCmake}app_frontend(\n    TECHNOLOGY ${manifest.frontend}\n    COMPONENTS ${componentNames}\n${missingComponents.length ? `    MISSING_COMPONENTS ${missingComponents.join(' ')}\n` : ''})\napp_test()\napp_install()\n`;
    const makeAndInstall = [
        '#!/usr/bin/env bash',
        'set -euo pipefail',
        '',
        '# the Makefile of the applications directory (the parent of the application directory) builds the application',
        `APPS_DIR=\"${dirname(appDirectory)}\"`,
        `APP=\"${appName}\"`,
        'MODE=\"${1:-install}\"',
        '',
        'if [[ \"$MODE\" != \"install\" && \"$MODE\" != \"build\" ]]; then',
        "    printf '[make_and_install] ERROR: unknown mode \"%s\" (expected: build or install)\\n' \"$MODE\"",
        '    exit 1',
        'fi',
        '',
        "printf 'Parameters:\\n\\tMODE=%s\\n\\tAPP=%s\\n\\tAPPS_DIR=%s\\n\\n' \"$MODE\" \"$APP\" \"$APPS_DIR\"",
        '',
        'make -C \"$APPS_DIR\" \"$MODE\" APP=\"$APP\"',
        ''
    ].join('\n');
    removeStaleFiles(outputDirectory, new Set(externalBackend ? ['app.cmake'] : ['main.cpp', 'app.cmake']));
    if (!externalBackend) {
        writeIfChanged(resolve(outputDirectory, 'main.cpp'), main);
    }
    writeIfChanged(resolve(outputDirectory, 'app.cmake'), cmake);
    writeExecutableIfChanged(resolve(appDirectory, 'make_and_install'), makeAndInstall);
}

function generatedMain(outputDirectory, components, appName, host, port) {
    const headers = components.map(component => relative(outputDirectory, resolve(component.directory, component.description.backend.cpp.header)));
    const appHeader = relative(outputDirectory, resolve(frameworkDirectory(), 'cpp', 'app.hpp'));
    const registrations = components.map(component => `    ${component.description.backend.cpp.register}(server, root);`).join('\n');
    return `${headers.map(header => `#include "${header}"`).join('\n')}\n#include "${appHeader}"\n#include <httplib.h>\n\n`
        + `static constexpr const char* HOST = "${host}";\nstatic constexpr int PORT = ${port};\n\n`
        + 'static void registerGeneratedRoutes(httplib::Server& server, const fs::path& root);\n\n'
        + `int main(int argc, char** argv) {\n    return runApp(argc, argv, "${appName}", HOST, PORT, registerGeneratedRoutes);\n}\n\n`
        + `static void registerGeneratedRoutes(httplib::Server& server, const fs::path& root) {\n${registrations}\n}\n`;
}

// the apps-framework directory: the parent of this generator directory
function frameworkDirectory() {
    return resolve(dirname(fileURLToPath(import.meta.url)), '..');
}

function removeStaleFiles(directory, expectedFiles) {
    if (!existsSync(directory)) {
        mkdirSync(directory, { recursive: true });
        return;
    }
    for (const name of readdirSync(directory)) {
        if (!expectedFiles.has(name)) {
            rmSync(resolve(directory, name), { recursive: true, force: true });
        }
    }
}

function writeIfChanged(file, content) {
    if (existsSync(file) && readFileSync(file, 'utf8') === content) {
        return;
    }
    writeFileSync(file, content);
}

function writeExecutableIfChanged(file, content) {
    writeIfChanged(file, content);
    chmodSync(file, 0o755);
}
