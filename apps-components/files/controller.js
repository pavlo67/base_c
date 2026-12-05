import { h } from 'preact';
import { useState, useEffect } from 'preact/hooks';
import { get } from '../../apps-framework/js/http.js';
import { View } from './view.jsx';

export function Controller({ initialParameters = {} }) {
    const [data, setData] = useState({ path: '', entries: [] });
    const [error, setError] = useState('');
    const [showingReferences, setShowingReferences] = useState(false);
    const [selectedIndex, setSelectedIndex] = useState(0);

    useEffect(() => {
        open(initialParameters.path || '');
    }, []);

    return h(View, {
        data,
        error,
        selectedIndex,
        showingReferences,
        active: initialParameters.active,
        onActivate: activateSelected,
        onMoveSelection: moveSelection,
        onSelect: selectIndex,
        referenceParameters: {
            viewerReplaceList: initialParameters.viewerReplaceList,
            viewerIndex: initialParameters.viewerIndex
        }
    });

    async function open(path) {
        try {
            const nextData = await get('files', 'list', { path });
            setData(nextData);
            setShowingReferences(false);
            setSelectedIndex(nextData.path ? 1 : 0);
            setError('');
        } catch (error) {
            setError(error.message);
        }
    }

    async function openReferences(path) {
        try {
            const nextData = await get('files', 'references', { path });
            setData(nextData);
            setShowingReferences(true);
            const firstIndex = nextData.entries.length ? 1 : 0;
            setSelectedIndex(firstIndex);
            setError('');
        } catch (error) {
            setError(error.message);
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
