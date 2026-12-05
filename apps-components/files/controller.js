import { h } from 'preact';
import { useState, useEffect } from 'preact/hooks';
import { get } from '../../apps-framework/js/http.js';
import { View } from './view.jsx';

export function Controller({ initialParameters = {} }) {
    const [data, setData] = useState({ path: '', entries: [] });
    const [error, setError] = useState('');
    const [showingReferences, setShowingReferences] = useState(false);
    const [selectedIndex, setSelectedIndex] = useState(0);
    const [details, setDetails] = useState([]);

    useEffect(() => {
        open(initialParameters.path || '');
    }, []);

    return h(View, {
        data,
        error,
        selectedIndex,
        showingReferences,
        details,
        active: initialParameters.active,
        onActivate: activateSelected,
        onMoveSelection: moveSelection,
        onSelect: selectIndex
    });

    async function open(path) {
        try {
            const nextData = await get('files', 'list', { path });
            setData(nextData);
            setShowingReferences(false);
            setDetails([]);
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
            if (nextData.entries.length && nextData.entries[0].type === 'detection_frame') {
                const response = await get('files', 'reference-details', {path: nextData.path, key: nextData.entries[0].name});
                setDetails(response.lines);
            } else {
                setDetails([]);
            }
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
        const entry = data.entries[index - (data.path ? 1 : 0)];
        if (!showingReferences || !entry || entry.type !== 'detection_frame') {
            setDetails([]);
            return;
        }
        try {
            const response = await get('files', 'reference-details', {path: data.path, key: entry.name});
            setDetails(response.lines);
        } catch (error) {
            setError(error.message);
            setDetails([]);
        }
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
            openReference(entry);
        } else if (entry.directory) {
            open([data.path, entry.name].filter(Boolean).join('/'));
        } else if (entry.references) {
            openReferences([data.path, entry.name].filter(Boolean).join('/'));
        } else if (initialParameters.onViewerOpen) {
            initialParameters.onViewerOpen([data.path, entry.name].filter(Boolean).join('/'));
        }
    }

    function openReference(entry) {
        if (entry.type !== 'detection_frame' || !entry.refs.length || !initialParameters.onReferenceOpen) {
            return;
        }
        const range = entry.refs[0];
        const parentPath = data.path.split('/').slice(0, -1).join('/');
        initialParameters.onReferenceOpen({
            path: [parentPath, range.baseRef].filter(Boolean).join('/'),
            refStart: range.refStart,
            refFinish: range.refFinish
        });
    }
}
