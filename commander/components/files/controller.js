import { h } from 'preact';
import { useState, useEffect, useCallback } from 'preact/hooks';
import { get } from '@app-framework/http.js';
import { MessagesProvider, useMessages } from '@app-framework/messages.jsx';
import { useFileOperations } from '@components/file_operations/controller.js';
import { markCommands } from './commands.js';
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
    // the mark / unmark by mask dialog: {kind (a markCommands key), value, filesOnly} or null
    const [maskDialog, setMaskDialog] = useState(null);
    const { error: showError } = useMessages();
    const operations = useFileOperations({directory: data.path, otherDirectory: initialParameters.otherDirectory, showError, onDone: onOperationDone});

    useEffect(() => {
        open(initialParameters.path || '');
    }, []);
    useEffect(() => { if (initialParameters.openRequest) { open(initialParameters.openRequest.path); } }, [initialParameters.openRequest]);
    useEffect(() => { if (initialParameters.selectRequest) { selectPath(initialParameters.selectRequest.path); } }, [initialParameters.selectRequest]);
    // refreshRequest: {selects: [paths]}; a path of the directory shown becomes the selection
    useEffect(() => {
        if (initialParameters.refreshRequest && data.path && !showingReferences) {
            const selected = (initialParameters.refreshRequest.selects || []).find(path => parentPath(path) === data.path);
            reload(selected ? selected.slice(selected.lastIndexOf('/') + 1) : selectedName(), []);
        }
    }, [initialParameters.refreshRequest]);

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
        onCommand: runCommand,
        enabledCommands: showingReferences ? {} : {view: true, copy: true, move: true, create: true, remove: true},
        marked,
        markedSummary: markedSummary(),
        onToggleMark: toggleMark,
        operations,
        dialogOpen: Boolean(operations.dialog || maskDialog),
        maskDialog,
        onMaskDialogChange: patch => setMaskDialog(current => current && {...current, ...patch}),
        onMaskDialogConfirm: () => {
            applyMask(maskDialog.value, maskDialog.filesOnly, maskDialog.kind === 'markByMask');
            setMaskDialog(null);
        },
        onMaskDialogCancel: () => setMaskDialog(null),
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
        const command = operations.commandOf(event);
        const markCommand = event.ctrlKey || event.altKey || event.metaKey ? null : Object.entries(markCommands).find(([, item]) => item.keys.includes(event.key));
        if (command && command.name !== 'edit') {
            runCommand(command.name, command.quick);
            return true;
        }
        if (!markCommand) {
            return false;
        }
        if (showingReferences) {
            return true;
        }
        const name = markCommand[0];
        if (name === 'markByMask' || name === 'unmarkByMask') {
            setMaskDialog({kind: name, value: '*', filesOnly: true});
        } else if (name === 'toggle') {
            toggleMark(selectedIndex);
            moveSelection(1);
        } else if (name === 'invert') {
            setMarked(current => new Set(data.entries.filter(entry => !entry.directory && !current.has(entry.name)).map(entry => entry.name)
                .concat([...current].filter(item => data.entries.some(entry => entry.directory && entry.name === item)))));
        }
        return true;
    }

    // a bottom bar command (also from its keys); quick: Ctrl, without a dialog
    function runCommand(name, quick) {
        if (showingReferences) {
            return;
        }
        if (name === 'view') {
            if (viewablePath(selectedIndex)) {
                activateIndex(selectedIndex, false);
            }
        } else if (name !== 'edit') {
            operations.start(name, operationItems(), quick);
        }
    }

    // after an operation: the selection stays at its place (the next entry, when the selected one is gone); a new entry becomes the selection
    async function onOperationDone({ kind, processed, targetPath }) {
        await reload(kind === 'create' ? targetPath.slice(targetPath.lastIndexOf('/') + 1) : selectedName(), processed);
        initialParameters.onChanged?.({targetPath});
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

    // the marked entries in the listing order, otherwise the selected entry ('..' is never an item)
    function operationItems() {
        const markedEntries = data.entries.filter(entry => marked.has(entry.name));
        const entries = markedEntries.length ? markedEntries : data.entries.filter(entry => entry.name === selectedName());
        return entries.map(entry => ({name: entry.name, path: [data.path, entry.name].filter(Boolean).join('/'), directory: entry.directory}));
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

    function applyMask(mask, filesOnly, mark) {
        const expression = maskExpression(mask);
        const names = data.entries.filter(entry => !(filesOnly && entry.directory) && expression.test(entry.name)).map(entry => entry.name);
        setMarked(current => {
            const next = new Set(current);
            names.forEach(name => mark ? next.add(name) : next.delete(name));
            return next;
        });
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
