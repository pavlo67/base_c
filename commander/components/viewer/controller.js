import { h } from 'preact';
import { useState, useEffect, useRef } from 'preact/hooks';
import { get, url } from '@app-framework/http.js';
import { imageNavigationCommands, viewerSettingsCommands, viewerPanelCommands } from './commands.js';
import { useFileOperations } from '@components/file_operations/controller.js';
import { View } from './view.jsx';

const SETTINGS_STORAGE_KEY = 'viewer.settings';
const DEFAULT_SETTINGS = {zoom: 'fit', smooth: false, textWrap: 'auto'};
const TEXT_WRAP_MODES = ['auto', 'wrap', 'pre'];
const ZOOM_STEP = 1.25;
const MINIMUM_ZOOM = 0.05;
const MAXIMUM_ZOOM = 64;

export function Controller({ initialParameters = {} }) {
    const [data, setData] = useState({path: '', images: []});
    const [error, setError] = useState('');
    const [index, setIndex] = useState(0);
    const [content, setContent] = useState({src: '', text: '', type: '', textMode: '', dimensions: null});
    const [settings, setSettings] = useState(loadViewerSettings);
    const [viewport, setViewport] = useState(null);
    const transitionNumber = useRef(0);
    const actionRunning = useRef(false);
    const actions = initialParameters.actions || [];
    // the file operations act on the current file of a server directory (not on a local file); create puts an entry beside it
    const currentPath = currentFilePath();
    const operations = useFileOperations({directory: currentPath ? parentPath(currentPath) : '', otherDirectory: initialParameters.otherDirectory,
        showError: setError, onDone: onOperationDone});

    useEffect(() => { saveViewerSettings(settings); }, [settings]);
    // the displayed object URL is released once the next content is rendered (or on unmount), so only the current file stays in memory
    useEffect(() => {
        const source = content.src;
        return () => { if (source) { URL.revokeObjectURL(source); } };
    }, [content.src]);
    useEffect(() => { if (initialParameters.directory) { reloadDirectory(initialParameters.directory, 0); } }, [initialParameters.directory]);
    useEffect(() => { if (initialParameters.selectedViewerPath) { openSelectedFile(initialParameters.selectedViewerPath); } }, [initialParameters.selectedViewerPath]);
    useEffect(() => { if (initialParameters.openRequest) { openSelectedFile(initialParameters.openRequest.path); } }, [initialParameters.openRequest]);
    useEffect(() => { if (initialParameters.viewerReplacement) { replaceList(initialParameters.viewerReplacement); } }, [initialParameters.viewerReplacement]);
    useEffect(() => { if (initialParameters.refreshRequest) { refreshList(); } }, [initialParameters.refreshRequest]);
    useEffect(() => {
        const onKeyDown = event => {
            if (!initialParameters.active || operations.dialog) { return; }
            const operation = operations.commandOf(event);
            if (operation && operationsEnabled()[operation.name]) {
                event.preventDefault();
                runOperation(operation.name, operation.quick);
                return;
            }
            if (initialParameters.onClose && viewerPanelCommands.close.keys.includes(event.code) && !event.ctrlKey && !event.altKey && !event.metaKey) {
                event.preventDefault();
                initialParameters.onClose();
                return;
            }
            const command = Object.entries(imageNavigationCommands).find(([, item]) => item.keys.includes(event.code));
            if (command) {
                event.preventDefault();
                navigate(command[0]);
                return;
            }
            const setting = Object.entries(viewerSettingsCommands).find(([, item]) => item.kind === contentKind(content) && item.keys.includes(event.code));
            if (setting && !event.ctrlKey && !event.altKey && !event.metaKey) {
                event.preventDefault();
                applySetting(setting[0]);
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
    }, [data, index, initialParameters.active, initialParameters.onClose, actions, content, settings, viewport, operations]);

    return h(View, {data, index, error, content, actions, pickerEnabled: data.pickerEnabled !== false, onOpenFile: openLocalFile, onNavigate: navigate,
        onAction: runAction, kind: contentKind(content), settings, scale: currentScale(), textMode: settings.textWrap === 'auto' ? content.textMode : settings.textWrap,
        onSetting: applySetting, onViewportResize: setViewport, onClose: initialParameters.onClose, active: initialParameters.active,
        operations, enabledCommands: operationsEnabled(), onCommand: runOperation});

    // F3 and F4 are not viewer commands
    function operationsEnabled() {
        return currentPath ? {copy: true, move: true, create: true, remove: true} : {};
    }

    function runOperation(name, quick) {
        if (currentPath && operationsEnabled()[name]) {
            operations.start(name, [{name: currentPath.slice(currentPath.lastIndexOf('/') + 1), path: currentPath, directory: false}], quick);
        }
    }

    // after an operation the directory is reread at the same index (a moved or deleted file gives way to the next one);
    // a replaced list (data.path is empty) just drops a moved or deleted item
    async function onOperationDone({ kind, targetPath }) {
        let shownPath = currentPath;
        if (data.path) {
            shownPath = await reloadDirectory(parentPath(currentPath), index);
        } else if (kind === 'move' || kind === 'remove') {
            const images = data.images.filter((item, itemIndex) => itemIndex !== index);
            const nextIndex = Math.max(0, Math.min(index, images.length - 1));
            setData({...data, images});
            setIndex(nextIndex);
            shownPath = images[nextIndex]?.path || '';
            if (shownPath) {
                await showRemoteFile(shownPath).catch(failure => setError(failure.message));
            } else {
                clearContent();
            }
        }
        initialParameters.onChanged?.({targetPath, currentPath: shownPath});
    }

    // rereads the directory shown after a change made elsewhere: the current file stays, or the file at its place is shown (and reported)
    async function refreshList() {
        if (!data.path) { return; }
        try {
            const current = data.images[index];
            const nextData = await get('viewer', 'list', {path: data.path});
            const kept = nextData.images.indexOf(current);
            const nextIndex = kept >= 0 ? kept : Math.max(0, Math.min(index, nextData.images.length - 1));
            setData(nextData);
            setIndex(nextIndex);
            if (kept >= 0) { return; }
            if (nextData.images.length) {
                const path = `${nextData.path}/${nextData.images[nextIndex]}`;
                await showRemoteFile(path);
                initialParameters.onFileChange?.(path);
            } else {
                clearContent();
            }
        } catch (failure) { setError(failure.message); }
    }

    function currentFilePath() {
        const item = data.images[index];
        if (!item) { return ''; }
        return item.path || (data.path ? `${data.path}/${item}` : '');
    }

    function applySetting(name) {
        // limits never reverse the zoom direction (a fitted tiny image may already exceed MAXIMUM_ZOOM)
        if (name === 'zoomIn') { setSettings({...settings, zoom: Math.max(currentScale(), Math.min(MAXIMUM_ZOOM, currentScale() * ZOOM_STEP))}); }
        if (name === 'zoomOut') { setSettings({...settings, zoom: Math.min(currentScale(), Math.max(MINIMUM_ZOOM, currentScale() / ZOOM_STEP))}); }
        if (name === 'zoomFit') { setSettings({...settings, zoom: 'fit'}); }
        if (name === 'zoomActual') { setSettings({...settings, zoom: 1}); }
        if (name === 'interpolation') { setSettings({...settings, smooth: !settings.smooth}); }
        if (name === 'textWrap') { setSettings({...settings, textWrap: TEXT_WRAP_MODES[(TEXT_WRAP_MODES.indexOf(settings.textWrap) + 1) % TEXT_WRAP_MODES.length]}); }
    }

    // CSS pixels per image pixel; in 'fit' mode derived from the viewport and the image dimensions
    function currentScale() {
        if (settings.zoom !== 'fit') { return settings.zoom; }
        if (!content.dimensions || !viewport) { return 1; }
        return Math.min(viewport.width / content.dimensions.width, viewport.height / content.dimensions.height);
    }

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
            setError('');
            if (nextData.images.length) {
                const path = `${nextData.path}/${nextData.images[nextIndex]}`;
                await showRemoteFile(path);
                return path;
            }
            clearContent();
        } catch (failure) { setError(failure.message); }
        return '';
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
            const listedIndex = directory === data.path ? data.images.indexOf(name) : -1;
            if (listedIndex >= 0) {
                setIndex(listedIndex);
                await showRemoteFile(path);
                setError('');
                return;
            }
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
            initialParameters.onFileChange?.(path);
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

    // source: an object URL owned by this call; it is released unless it becomes the displayed content
    async function showBlob(blob, source) {
        let shown = false;
        try {
            const type = blob.type || 'application/octet-stream';
            const textMode = type.startsWith('text/') || ['application/json', 'application/yaml', 'application/octet-stream'].includes(type) ? 'wrap' : '';
            const text = textMode ? await blob.text() : '';
            const transition = ++transitionNumber.current;
            let dimensions = null;
            if (type.startsWith('image/')) {
                dimensions = await new Promise((resolve, reject) => {
                    const image = new Image();
                    image.onload = () => resolve({width: image.naturalWidth, height: image.naturalHeight});
                    image.onerror = () => reject(Error(`Cannot decode image ${blob.name || type}`));
                    image.src = source;
                });
            }
            if (transition === transitionNumber.current) {
                setContent({src: source, text, type, textMode: type === 'application/json' && isPrettyJson(text) ? 'pre' : textMode, dimensions});
                shown = true;
            }
        } finally {
            if (!shown) { URL.revokeObjectURL(source); }
        }
    }
}

function parentPath(path) {
    const separator = path.lastIndexOf('/');
    return separator <= 0 ? '/' : path.slice(0, separator);
}

function contentKind(content) {
    if (content.textMode) { return 'text'; }
    if (content.type.startsWith('image/')) { return 'image'; }
    return '';
}

function loadViewerSettings() {
    try {
        const stored = JSON.parse(localStorage.getItem(SETTINGS_STORAGE_KEY) || '{}');
        const settings = {...DEFAULT_SETTINGS, ...stored};
        if (settings.zoom !== 'fit' && !(typeof settings.zoom === 'number' && settings.zoom > 0)) { settings.zoom = DEFAULT_SETTINGS.zoom; }
        if (!TEXT_WRAP_MODES.includes(settings.textWrap)) { settings.textWrap = DEFAULT_SETTINGS.textWrap; }
        settings.smooth = settings.smooth === true;
        return settings;
    } catch {
        return {...DEFAULT_SETTINGS};
    }
}

function saveViewerSettings(settings) {
    try {
        localStorage.setItem(SETTINGS_STORAGE_KEY, JSON.stringify(settings));
    } catch {}
}

function isPrettyJson(text) {
    try {
        return JSON.stringify(JSON.parse(text)) !== text;
    } catch {
        return false;
    }
}
