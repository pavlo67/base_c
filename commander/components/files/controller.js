import { h } from 'preact';
import { useState, useEffect, useCallback } from 'preact/hooks';
import { get, post } from '@app-framework/http.js';
import { MessagesProvider, useMessages } from '@app-framework/messages.jsx';
import { fileCommands, markCommands, dialogKinds } from './commands.js';
import { View } from './view.jsx';

export function Controller({ initialParameters = {} }) {
    return h(MessagesProvider, null, h(FilesController, {initialParameters}));
}

function FilesController({ initialParameters }) {
    const [data, setData] = useState({ path: '', entries: [] });
    const [showingReferences, setShowingReferences] = useState(false);
    const [selectedIndex, setSelectedIndex] = useState(0);
    const [referencesListHeight, setReferencesListHeight] = useState(33);
    const [marked, setMarked] = useState(() => new Set());
    // {kind (a dialogKinds key), items (names), value, filesOnly, createKind, progress, error, running} or null
    const [dialog, setDialog] = useState(null);
    const { error: showError } = useMessages();

    useEffect(() => {
        open(initialParameters.path || '');
    }, []);
    useEffect(() => { if (initialParameters.openRequest) { open(initialParameters.openRequest.path); } }, [initialParameters.openRequest]);
    useEffect(() => { if (initialParameters.selectRequest) { selectPath(initialParameters.selectRequest.path); } }, [initialParameters.selectRequest]);
    useEffect(() => { if (initialParameters.refreshRequest && data.path && !showingReferences) { reload(selectedName(), []); } }, [initialParameters.refreshRequest]);

    const onReferenceDividerPointerDown = useCallback(event => {
        event.preventDefault();
        const container = event.currentTarget.closest('.nc');
        const onPointerMove = moveEvent => {
            const bounds = container.getBoundingClientRect();
            const percent = (moveEvent.clientY - bounds.top) * 100 / bounds.height;
            setReferencesListHeight(Math.max(15, Math.min(80, percent)));
        };
        const onPointerUp = () => {
            removeEventListener('pointermove', onPointerMove);
            removeEventListener('pointerup', onPointerUp);
        };
        addEventListener('pointermove', onPointerMove);
        addEventListener('pointerup', onPointerUp);
    }, []);

    return h(View, {
        data,
        selectedIndex,
        showingReferences,
        active: initialParameters.active,
        onActivate: activateSelected,
        onActivateIndex: activateIndex,
        onMoveSelection: moveSelection,
        onSelect: selectIndex,
        onCommandKey: runCommandKey,
        marked,
        markedSummary: markedSummary(),
        onToggleMark: toggleMark,
        dialog,
        onDialogChange: patch => setDialog(current => current && {...current, ...patch}),
        onDialogConfirm: confirmDialog,
        onDialogCancel: () => { if (!dialog?.running) { setDialog(null); } },
        referencesListHeight,
        onReferenceDividerPointerDown,
        referenceComponents: initialParameters.referenceComponents || {},
        referenceParameters: {
            viewerReplaceList: initialParameters.viewerReplaceList,
            viewerMove: initialParameters.viewerMove
        }
    });

    async function open(path) {
        try {
            const nextData = await get('files', 'list', { path });
            showDirectory(nextData);
        } catch (failure) {
            const requestedPath = path || '/';
            const fallback = await openNearestParent(path);
            if (fallback) {
                showDirectory(fallback);
            }
            showError(`${requestedPath}: ${failure.message}`);
        }
    }

    async function openNearestParent(path) {
        let candidate = parentPath(path);
        while (candidate !== null) {
            try {
                return await get('files', 'list', {path: candidate});
            } catch {
                candidate = parentPath(candidate);
            }
        }
        return null;
    }

    function showDirectory(nextData) {
        setData(nextData);
        setShowingReferences(false);
        setSelectedIndex(nextData.path ? 1 : 0);
        setMarked(new Set());
        initialParameters.onDirectoryChange?.(nextData.path);
    }

    // rereads the directory shown: the selection stays on preferredName (or at its place), marks stay except on the processed names
    async function reload(preferredName, processed) {
        try {
            const nextData = await get('files', 'list', {path: data.path});
            const offset = nextData.path ? 1 : 0;
            const names = nextData.entries.map(entry => entry.name);
            const index = names.indexOf(preferredName);
            setData(nextData);
            setShowingReferences(false);
            setSelectedIndex(Math.max(0, index >= 0 ? index + offset : Math.min(selectedIndex, names.length - 1 + offset)));
            setMarked(current => new Set([...current].filter(name => names.includes(name) && !processed.includes(name))));
        } catch {
            open(data.path);
        }
    }

    async function openReferences(path) {
        try {
            const nextData = await get('files', 'references', { path });
            setData(nextData);
            setShowingReferences(true);
            const firstIndex = nextData.entries.length ? 1 : 0;
            setSelectedIndex(firstIndex);
        } catch (error) {
            showError(`${path}: ${error.message}`);
        }
    }

    function moveSelection(direction) {
        const entryCount = data.entries.length + (data.path ? 1 : 0);
        if (entryCount === 0) {
            return;
        }
        selectIndex(Math.max(0, Math.min(entryCount - 1, selectedIndex + direction)));
    }

    // a selection made by the user; a viewable file is reported to onSelectionChange (the linked viewer)
    function selectIndex(index) {
        setSelectedIndex(index);
        const path = viewablePath(index);
        if (path) {
            initialParameters.onSelectionChange?.(path);
        }
    }

    // a selection requested from outside (the linked viewer moved to path): applied only in the directory shown, not reported back
    function selectPath(path) {
        const separator = path.lastIndexOf('/');
        const directory = separator <= 0 ? '/' : path.slice(0, separator);
        if (showingReferences || directory !== data.path) {
            return;
        }
        const index = data.entries.findIndex(entry => entry.name === path.slice(separator + 1));
        if (index >= 0) {
            setSelectedIndex(index + (data.path ? 1 : 0));
        }
    }

    // inOther: the directory or the viewer opens in the other panel
    function activateSelected(inOther) {
        activateIndex(selectedIndex, inOther);
    }

    function activateIndex(index, inOther) {
        setSelectedIndex(index);
        if (data.path && index === 0) {
            openDirectory(parentPath(data.path) || '/', inOther);
            return;
        }
        const entry = data.entries[index - (data.path ? 1 : 0)];
        if (!entry || showingReferences) {
            return;
        }
        const path = [data.path, entry.name].filter(Boolean).join('/');
        if (entry.directory) {
            openDirectory(path, inOther);
        } else if (entry.references) {
            openReferences(path);
        } else {
            initialParameters.onViewerOpen?.(path, inOther);
        }
    }

    function openDirectory(path, inOther) {
        if (inOther && initialParameters.onDirectoryOpenOther) {
            initialParameters.onDirectoryOpenOther(path);
        } else {
            open(path);
        }
    }

    // returns true when the key event is a command handled here
    function runCommandKey(event) {
        if (event.ctrlKey || event.altKey || event.metaKey) {
            return false;
        }
        const command = Object.entries(fileCommands).find(([, item]) => item.enabled && item.keys.includes(event.code));
        const markCommand = Object.entries(markCommands).find(([, item]) => item.keys.includes(event.key));
        if (!command && !markCommand) {
            return false;
        }
        if (showingReferences) {
            return true;
        }
        const name = command ? command[0] : markCommand[0];
        if (name === 'view' && viewablePath(selectedIndex)) {
            activateIndex(selectedIndex, false);
        } else if (name === 'copy' || name === 'move' || name === 'remove') {
            const items = operationItems();
            if (items.length) {
                const directoryCount = data.entries.filter(entry => entry.directory && items.includes(entry.name)).length;
                setDialog({kind: name, items, directoryCount, value: name === 'remove' ? '' : initialParameters.otherDirectory || data.path});
            }
        } else if (name === 'create') {
            setDialog({kind: name, items: [], value: '', createKind: 'directory'});
        } else if (name === 'markByMask' || name === 'unmarkByMask') {
            setDialog({kind: name, items: [], value: '*', filesOnly: true});
        } else if (name === 'toggle') {
            toggleMark(selectedIndex);
            moveSelection(1);
        } else if (name === 'invert') {
            setMarked(current => new Set(data.entries.filter(entry => !entry.directory && !current.has(entry.name)).map(entry => entry.name)
                .concat([...current].filter(item => data.entries.some(entry => entry.directory && entry.name === item)))));
        }
        return true;
    }

    function toggleMark(index) {
        const entry = showingReferences ? null : data.entries[index - (data.path ? 1 : 0)];
        if (!entry) {
            return;
        }
        setMarked(current => {
            const next = new Set(current);
            if (!next.delete(entry.name)) {
                next.add(entry.name);
            }
            return next;
        });
    }

    // the marked names in the listing order, otherwise the selected entry ('..' is never an item)
    function operationItems() {
        const markedNames = data.entries.filter(entry => marked.has(entry.name)).map(entry => entry.name);
        if (markedNames.length) {
            return markedNames;
        }
        const name = selectedName();
        return name ? [name] : [];
    }

    function selectedName() {
        return data.entries[selectedIndex - (data.path ? 1 : 0)]?.name || '';
    }

    function markedSummary() {
        const entries = data.entries.filter(entry => marked.has(entry.name));
        if (!entries.length) {
            return '';
        }
        const size = entries.reduce((sum, entry) => sum + (entry.directory ? 0 : entry.size), 0);
        return `${size} bytes in ${entries.length} marked ${entries.length === 1 ? 'item' : 'items'}`;
    }

    async function confirmDialog() {
        if (!dialog || dialog.running) {
            return;
        }
        if (dialog.kind === 'markByMask' || dialog.kind === 'unmarkByMask') {
            applyMask(dialog.value, dialog.filesOnly, dialog.kind === 'markByMask');
            setDialog(null);
        } else if (dialog.kind === 'create') {
            await createEntry();
        } else {
            await runItemsOperation();
        }
    }

    function applyMask(mask, filesOnly, mark) {
        const expression = maskExpression(mask);
        const names = data.entries.filter(entry => !(filesOnly && entry.directory) && expression.test(entry.name)).map(entry => entry.name);
        setMarked(current => {
            const next = new Set(current);
            names.forEach(name => mark ? next.add(name) : next.delete(name));
            return next;
        });
    }

    async function createEntry() {
        const name = dialog.value.trim();
        if (!name) {
            setDialog({...dialog, error: 'A name is required'});
            return;
        }
        try {
            setDialog({...dialog, running: true, error: ''});
            await post('files', 'create', {directory: data.path, name, kind: dialog.createKind});
            setDialog(null);
            await reload(name, []);
            initialParameters.onChanged?.();
        } catch (failure) {
            setDialog({...dialog, running: false, error: failure.message});
        }
    }

    // copy, move, remove: one request per item; the first failure stops the operation and stays in the dialog
    async function runItemsOperation() {
        const kind = dialogKinds[dialog.kind];
        const items = dialog.items;
        const typed = dialog.value.trim();
        const target = typed.startsWith('/') ? typed : [data.path, typed].filter(Boolean).join('/');
        const processed = [];
        let failureMessage = '';
        setDialog({...dialog, running: true, error: '', progress: `0/${items.length}`});
        try {
            if (dialog.kind !== 'remove' && !typed) {
                throw Error('A target is required');
            }
            if (dialog.kind !== 'remove' && items.length > 1) {
                await get('files', 'list', {path: target}).catch(() => { throw Error(`Not a directory: ${target}`); });
            }
            for (const name of items) {
                const source = [data.path, name].filter(Boolean).join('/');
                await post('files', kind.endpoint, dialog.kind === 'remove' ? {path: source} : {source, target});
                processed.push(name);
                setDialog(current => current && {...current, progress: `${processed.length}/${items.length}`});
            }
        } catch (failure) {
            failureMessage = processed.length || items.length > 1 ? `${kind.past} ${processed.length} of ${items.length}: ${failure.message}` : failure.message;
        }
        if (failureMessage) {
            const remaining = items.filter(name => !processed.includes(name));
            const directoryCount = data.entries.filter(entry => entry.directory && remaining.includes(entry.name)).length;
            setDialog(current => current && {...current, items: remaining, directoryCount, running: false, error: failureMessage});
        } else {
            setDialog(null);
        }
        if (processed.length) {
            await reload(selectedName(), processed);
            initialParameters.onChanged?.();
        }
    }

    function viewablePath(index) {
        const entry = showingReferences ? null : data.entries[index - (data.path ? 1 : 0)];
        return entry && !entry.directory && !entry.references ? [data.path, entry.name].filter(Boolean).join('/') : '';
    }

}

// a glob mask (* and ?) for whole names
function maskExpression(mask) {
    const pattern = (mask.trim() || '*').replace(/[.+^${}()|[\]\\]/g, '\\$&').replace(/\*/g, '.*').replace(/\?/g, '.');
    return new RegExp(`^${pattern}$`);
}

function parentPath(path) {
    if (!path || path === '/') {
        return null;
    }
    const separator = path.lastIndexOf('/');
    return separator <= 0 ? '/' : path.slice(0, separator);
}
