import { useState } from 'preact/hooks';
import { get, post } from '@app-framework/http.js';
import { operationCommands, dialogKinds } from './commands.js';

// The file operations of a host component (files, viewer): its dialogs, quick (Ctrl) runs and per-item requests.
// options: directory (where create puts a new entry), otherDirectory (the default target of copy and move),
// onDone({kind, processed (names), targetPath}) after any processed item, showError(message) for quick runs.
// An item: {name, path, directory}.
export function useFileOperations({ directory, otherDirectory, onDone, showError }) {
    // {kind (a dialogKinds key), items, directoryCount, value, createKind, progress, error, running} or null
    const [dialog, setDialog] = useState(null);

    return {
        dialog,
        // the command of a key event: {name, quick} or null; Ctrl is used only by the commands with quick
        commandOf(event) {
            if (event.altKey || event.metaKey) {
                return null;
            }
            const command = Object.entries(operationCommands).find(([, item]) => item.keys.includes(event.code));
            if (!command || (event.ctrlKey && !command[1].quick)) {
                return null;
            }
            return {name: command[0], quick: event.ctrlKey && Boolean(command[1].quick)};
        },
        start,
        change: patch => setDialog(current => current && {...current, ...patch}),
        confirm,
        cancel: () => { if (!dialog?.running) { setDialog(null); } }
    };

    // name: copy, move, create or remove; a quick run (a command with a Ctrl layer: move) goes at once into otherDirectory
    function start(name, items, quick) {
        if (name === 'create') {
            setDialog({kind: name, items: [], value: '', createKind: 'directory'});
            return;
        }
        if (!items.length) {
            return;
        }
        if (quick) {
            runItems(name, items, otherDirectory || directory, null);
            return;
        }
        setDialog({kind: name, items, directoryCount: items.filter(item => item.directory).length,
            value: name === 'remove' ? '' : otherDirectory || directory});
    }

    async function confirm() {
        if (!dialog || dialog.running) {
            return;
        }
        if (dialog.kind === 'create') {
            await createEntry();
            return;
        }
        const typed = dialog.value.trim();
        if (dialog.kind !== 'remove' && !typed) {
            setDialog({...dialog, error: 'A target is required'});
            return;
        }
        await runItems(dialog.kind, dialog.items, typed.startsWith('/') ? typed : [directory, typed].filter(Boolean).join('/'), dialog);
    }

    async function createEntry() {
        const name = dialog.value.trim();
        if (!name) {
            setDialog({...dialog, error: 'A name is required'});
            return;
        }
        try {
            setDialog({...dialog, running: true, error: ''});
            const result = await post('file_operations', 'create', {directory, name, kind: dialog.createKind});
            setDialog(null);
            await onDone({kind: 'create', processed: [], targetPath: result.path});
        } catch (failure) {
            setDialog({...dialog, running: false, error: failure.message});
        }
    }

    // one request per item; the first failure stops the run: in the dialog (it stays open with the rest) or by showError (a quick run)
    async function runItems(kind, items, target, shownDialog) {
        const operation = dialogKinds[kind];
        const processed = [];
        let targetPath = '';
        let failureMessage = '';
        if (shownDialog) {
            setDialog({...shownDialog, running: true, error: '', progress: `0/${items.length}`});
        }
        try {
            if (kind !== 'remove' && items.length > 1) {
                await get('files', 'list', {path: target}).catch(() => { throw Error(`Not a directory: ${target}`); });
            }
            for (const item of items) {
                const result = await post('file_operations', operation.endpoint, kind === 'remove' ? {path: item.path} : {source: item.path, target});
                processed.push(item.name);
                targetPath = kind === 'remove' ? '' : result.path;
                if (shownDialog) {
                    setDialog(current => current && {...current, progress: `${processed.length}/${items.length}`});
                }
            }
        } catch (failure) {
            failureMessage = processed.length || items.length > 1 ? `${operation.past} ${processed.length} of ${items.length}: ${failure.message}` : failure.message;
        }
        if (shownDialog && failureMessage) {
            const remaining = items.filter(item => !processed.includes(item.name));
            setDialog(current => current && {...current, items: remaining, directoryCount: remaining.filter(item => item.directory).length,
                running: false, error: failureMessage});
        } else if (shownDialog) {
            setDialog(null);
        } else if (failureMessage) {
            showError?.(failureMessage);
        }
        if (processed.length) {
            await onDone({kind, processed, targetPath});
        }
    }
}
