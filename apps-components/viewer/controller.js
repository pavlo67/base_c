import { h } from 'preact';
import { useState, useEffect, useRef } from 'preact/hooks';
import { get, url } from '../../apps-framework/js/http.js';
import { imageNavigationCommands } from './commands.js';
import { View } from './view.jsx';

export function Controller({ initialParameters = {} }) {
    const [data, setData] = useState({path: '', images: []});
    const [error, setError] = useState('');
    const [index, setIndex] = useState(0);
    const [content, setContent] = useState({src: '', text: '', type: '', textMode: '', dimensions: null});
    const transitionNumber = useRef(0);
    const actionRunning = useRef(false);
    const actions = initialParameters.actions || [];

    useEffect(() => { if (initialParameters.directory) { reloadDirectory(initialParameters.directory, 0); } }, [initialParameters.directory]);
    useEffect(() => { if (initialParameters.selectedViewerPath) { openSelectedFile(initialParameters.selectedViewerPath); } }, [initialParameters.selectedViewerPath]);
    useEffect(() => { if (initialParameters.openRequest) { openSelectedFile(initialParameters.openRequest.path); } }, [initialParameters.openRequest]);
    useEffect(() => { if (initialParameters.viewerReplacement) { replaceList(initialParameters.viewerReplacement); } }, [initialParameters.viewerReplacement]);
    useEffect(() => {
        const onKeyDown = event => {
            if (!initialParameters.active) { return; }
            const command = Object.entries(imageNavigationCommands).find(([, item]) => item.keys.includes(event.code));
            if (command) {
                event.preventDefault();
                navigate(command[0]);
                return;
            }
            const action = actions.find(item => item.keys?.includes(event.ctrlKey ? `Ctrl+${event.code}` : event.code));
            if (action) {
                event.preventDefault();
                runAction(action);
            }
        };
        addEventListener('keydown', onKeyDown);
        return () => removeEventListener('keydown', onKeyDown);
    }, [data, index, initialParameters.active, actions]);

    return h(View, {data, index, error, content, actions, pickerEnabled: data.pickerEnabled !== false, onOpenFile: openLocalFile, onNavigate: navigate,
        onAction: runAction});

    // action: {label, icon?, keys?, callback(directory, file) => Promise}; keys are event.code values, 'Ctrl+' prefixed when Ctrl is required;
    // afterwards the directory is reread at the same index
    async function runAction(action) {
        const item = data.images[index];
        if (!item || actionRunning.current) { return; }
        actionRunning.current = true;
        const path = item.path || `${data.path}/${item}`;
        const separator = path.lastIndexOf('/');
        const directory = separator <= 0 ? '/' : path.slice(0, separator);
        try {
            await action.callback(directory, path.slice(separator + 1));
            await reloadDirectory(directory, index);
        } catch (failure) {
            setError(failure.message);
        } finally {
            actionRunning.current = false;
        }
    }

    async function reloadDirectory(directory, preferredIndex) {
        try {
            const nextData = await get('viewer', 'list', {path: directory});
            const nextIndex = Math.max(0, Math.min(preferredIndex, nextData.images.length - 1));
            setData(nextData);
            setIndex(nextIndex);
            if (nextData.images.length) {
                await showRemoteFile(`${nextData.path}/${nextData.images[nextIndex]}`);
            } else {
                clearContent();
            }
            setError('');
        } catch (failure) { setError(failure.message); }
    }

    function clearContent() {
        ++transitionNumber.current;
        setContent({src: '', text: '', type: '', textMode: '', dimensions: null});
    }

    async function openSelectedFile(path) {
        try {
            const separator = path.lastIndexOf('/');
            const directory = separator <= 0 ? '/' : path.slice(0, separator);
            const name = path.slice(separator + 1);
            const nextData = await get('viewer', 'list', {path: directory});
            setData(nextData);
            setIndex(Math.max(0, nextData.images.indexOf(name)));
            await showRemoteFile(path);
            setError('');
        } catch (failure) { setError(failure.message); }
    }

    async function replaceList(replacement) {
        try {
            const items = replacement.items || [];
            const nextIndex = Math.max(0, Math.min(replacement.index || 0, Math.max(0, items.length - 1)));
            setData({path: '', absolutePath: '', images: items, pickerEnabled: replacement.pickerEnabled, seriesKey: replacement.seriesKey});
            setIndex(nextIndex);
            if (items.length) {
                await showRemoteFile(items[nextIndex].path);
            }
            initialParameters.onIndexChange?.(replacement.seriesKey, items[nextIndex]?.key || items[nextIndex]?.name || items[nextIndex]);
            setError('');
        } catch (failure) { setError(failure.message); }
    }

    function navigate(command) {
        if (!data.images.length) { return; }
        let next = index;
        if (command === 'previous') { next = (index + data.images.length - 1) % data.images.length; }
        if (command === 'next') { next = (index + 1) % data.images.length; }
        if (command === 'first') { next = 0; }
        if (command === 'last') { next = data.images.length - 1; }
        const item = data.images[next];
        const path = item.path || `${data.path}/${item}`;
        showRemoteFile(path).then(() => {
            setIndex(next);
            initialParameters.onIndexChange?.(data.seriesKey, item.key || item.name || item);
        }).catch(failure => setError(failure.message));
    }

    async function openLocalFile(file) {
        if (!file) { return; }
        await showBlob(file, URL.createObjectURL(file));
        setData({path: '', images: []});
        setIndex(0);
        setError('');
    }

    async function showRemoteFile(path) {
        const response = await fetch(url('viewer', 'content', {path}));
        if (!response.ok) { throw Error(`Cannot open ${path}`); }
        const blob = await response.blob();
        await showBlob(blob, URL.createObjectURL(blob));
    }

    async function showBlob(blob, source) {
        const type = blob.type || 'application/octet-stream';
        const textMode = type.startsWith('text/') || ['application/json', 'application/yaml', 'application/octet-stream'].includes(type) ? 'wrap' : '';
        const text = textMode ? await blob.text() : '';
        const transition = ++transitionNumber.current;
        let dimensions = null;
        if (type.startsWith('image/')) {
            dimensions = await new Promise((resolve, reject) => {
                const image = new Image();
                image.onload = () => resolve({width: image.naturalWidth, height: image.naturalHeight});
                image.onerror = reject;
                image.src = source;
            });
        }
        if (transition === transitionNumber.current) { setContent({src: source, text, type, textMode: type === 'application/json' && isPrettyJson(text) ? 'pre' : textMode, dimensions}); }
    }
}

function isPrettyJson(text) {
    try {
        return JSON.stringify(JSON.parse(text)) !== text;
    } catch {
        return false;
    }
}
