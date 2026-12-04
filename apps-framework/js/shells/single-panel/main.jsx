import { h } from 'preact';
import { appComponents } from '@app-components';

export function loadComponent(name, parameters = {}) {
    const Component = appComponents[name];
    if (!Component) {
        throw Error(`Unknown application component: ${name}`);
    }
    return h(Component, parameters);
}

export function Shell() {
    const [name] = Object.keys(appComponents);
    return loadComponent(name, {initialParameters: {path: new URLSearchParams(location.search).get('path') || ''}});
}
