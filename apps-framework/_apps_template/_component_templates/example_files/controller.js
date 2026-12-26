import { h } from 'preact';
import { useEffect, useState } from 'preact/hooks';
import { useBackendSession } from '@app-framework/app.jsx';
import { get } from '@app-framework/http.js';
import { exampleFilesCommands } from './commands.js';
import { View } from './view.jsx';

const API_COMPONENT = 'example_files';

// initialParameters: path — the initial directory relative to the backend root; active — the component receives keys;
// onFileOpen(path) — called for a selected file
export function Controller({ initialParameters = {} }) {
    const [path, setPath] = useState(initialParameters.path || '');
    const [data, setData] = useState({path: '', entries: []});
    const [error, setError] = useState('');
    const backendSession = useBackendSession();
    const active = initialParameters.active !== false;

    // reloads after a path change and after a backend restart
    useEffect(() => { load(path); }, [path, backendSession]);

    useEffect(() => {
        if (!active) {
            return undefined;
        }
        const onKeyDown = event => {
            const command = Object.values(exampleFilesCommands).find(item => item.keys.includes(event.key));
            if (command) {
                event.preventDefault();
                runCommand(command.command);
            }
        };
        addEventListener('keydown', onKeyDown);
        return () => removeEventListener('keydown', onKeyDown);
    }, [active, data]);

    return h(View, {data, error, onCommand: runCommand, onEntryOpen: openEntry});

    async function load(nextPath) {
        try {
            setData(await get(API_COMPONENT, 'list', {path: nextPath}));
            setError('');
        } catch (failure) {
            setError(failure.message);
        }
    }

    function runCommand(command) {
        if (command === 'up') {
            setPath(parentPath(data.path));
        } else if (command === 'reload') {
            load(path);
        }
    }

    function openEntry(entry) {
        const entryPath = [data.path, entry.name].filter(Boolean).join('/');
        if (entry.directory) {
            setPath(entryPath);
        } else {
            initialParameters.onFileOpen?.(entryPath);
        }
    }
}

function parentPath(path) {
    const separator = path.lastIndexOf('/');
    return separator < 0 ? '' : path.slice(0, separator);
}
