import { h } from 'preact';
import { useState, useEffect } from 'preact/hooks';
import { get } from '../../apps-framework/js/http.js';
import { View } from './view.jsx';

export function Controller({ initialParameters = {} }) {
    const [data, setData] = useState({ path: '', entries: [] });
    const [error, setError] = useState('');
    const [showingReferences, setShowingReferences] = useState(false);

    useEffect(() => {
        open(initialParameters.path || '');
    }, []);

    return h(View, {
        data,
        error,
        onOpen: name => open([data.path, name].filter(Boolean).join('/')),
        onReferences: name => openReferences([data.path, name].filter(Boolean).join('/')),
        onImageOpen: initialParameters.onImageOpen,
        onUp: () => showingReferences
            ? open(data.path.split('/').slice(0, -1).join('/'))
            : open(data.path.split('/').slice(0, -1).join('/')),
        showingReferences
    });

    async function open(path) {
        try {
            setData(await get('files', 'list', { path }));
            setShowingReferences(false);
            
            setError('');
        } catch (error) {
            setError(error.message);
        }
    }

    async function openReferences(path) {
        try {
            setData(await get('files', 'references', { path }));
            setShowingReferences(true);
            setError('');
        } catch (error) {
            setError(error.message);
        }
    }
}
