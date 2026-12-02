import { h } from 'preact';
import { useState, useEffect } from 'preact/hooks';
import { get } from '../../apps-framework/js/http.js';
import { View } from './view.jsx';

export function Controller() {
    const [data, setData] = useState({ path: '', entries: [] });
    const [error, setError] = useState('');
    

    useEffect(() => {
        open('');
    }, []);

    return h(View, {
        data,
        error,
        onOpen: name => open([data.path, name].filter(Boolean).join('/')),
        onUp: () => open(data.path.split('/').slice(0, -1).join('/'))
    });

    async function open(path) {
        try {
            setData(await get('files', 'list', { path }));
            
            setError('');
        } catch (error) {
            setError(error.message);
        }
    }
}
