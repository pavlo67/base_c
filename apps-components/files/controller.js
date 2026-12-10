import { h } from 'preact';
import { useState, useEffect, useCallback } from 'preact/hooks';
import { get } from '../../apps-framework/js/http.js';
import { MessagesProvider, useMessages } from '../../apps-framework/js/messages.jsx';
import { View } from './view.jsx';

export function Controller({ initialParameters = {} }) {
    return h(MessagesProvider, null, h(FilesController, {initialParameters}));
}

function FilesController({ initialParameters }) {
    const [data, setData] = useState({ path: '', entries: [] });
    const [showingReferences, setShowingReferences] = useState(false);
    const [selectedIndex, setSelectedIndex] = useState(0);
    const [referencesListHeight, setReferencesListHeight] = useState(33);
    const { error: showError } = useMessages();

    useEffect(() => {
        open(initialParameters.path || '');
    }, []);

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
        onMoveSelection: moveSelection,
        onSelect: selectIndex,
        referencesListHeight,
        onReferenceDividerPointerDown,
        referenceComponents: initialParameters.referenceComponents || {},
        referenceParameters: {
            viewerReplaceList: initialParameters.viewerReplaceList,
            viewerIndex: initialParameters.viewerIndex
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

    async function selectIndex(index) {
        setSelectedIndex(index);
    }

    function activateSelected() {
        if (data.path && selectedIndex === 0) {
            open(data.path === '/' ? '/' : data.path.slice(0, data.path.lastIndexOf('/')) || '/');
            return;
        }
        const entry = data.entries[selectedIndex - (data.path ? 1 : 0)];
        if (!entry) {
            return;
        }
        if (showingReferences) {
            return;
        } else if (entry.directory) {
            open([data.path, entry.name].filter(Boolean).join('/'));
        } else if (entry.references) {
            openReferences([data.path, entry.name].filter(Boolean).join('/'));
        } else if (initialParameters.onViewerOpen) {
            initialParameters.onViewerOpen([data.path, entry.name].filter(Boolean).join('/'));
        }
    }

}

function parentPath(path) {
    if (!path || path === '/') {
        return null;
    }
    const separator = path.lastIndexOf('/');
    return separator <= 0 ? '/' : path.slice(0, separator);
}
