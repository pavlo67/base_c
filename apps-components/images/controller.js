import { h } from 'preact';
import { useState, useEffect } from 'preact/hooks';
import { get, url } from '../../apps-framework/js/http.js';
import { View } from './view.jsx';

export function Controller() {
    const [data, setData] = useState({ path: '', images: [] });
    const [error, setError] = useState('');
    const [index, setIndex] = useState(0);

    useEffect(() => {
        open(new URLSearchParams(location.search).get('path') || '');
    }, []);

    return h(View, {
        data,
        index,
        error,
        src: data.images[index] ? url('images', 'content', {
            path: [data.path, data.images[index]].filter(Boolean).join('/')
        }) : null,
        onOpen: open,
        onPrev: () => setIndex(i => Math.max(0, i - 1)),
        onNext: () => setIndex(i => Math.max(0, Math.min(data.images.length - 1, i + 1)))
    });

    async function open(path) {
        try {
            setData(await get('images', 'list', { path }));
            setIndex(0);
            setError('');
        } catch (error) {
            setError(error.message);
        }
    }
}
