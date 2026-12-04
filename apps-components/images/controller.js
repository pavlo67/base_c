import { h } from 'preact';
import { useState, useEffect, useRef } from 'preact/hooks';
import { get, url } from '../../apps-framework/js/http.js';
import { imageNavigationCommands } from './commands.js';
import { View } from './view.jsx';

export function Controller({ initialParameters = {} }) {
    const [data, setData] = useState({ path: '', images: [] });
    const [error, setError] = useState('');
    const [index, setIndex] = useState(0);
    const [src, setSrc] = useState('');
    const transitionNumber = useRef(0);

    useEffect(() => {
        if (!initialParameters.selectedImagePath && !initialParameters.deferLoad) {
            open(initialParameters.path || '');
        }
    }, []);

    useEffect(() => {
        if (initialParameters.selectedImagePath) {
            openSelectedImage(initialParameters.selectedImagePath);
        }
    }, [initialParameters.selectedImagePath]);

    useEffect(() => {
        if (initialParameters.referenceRange) {
            openReferenceRange(initialParameters.referenceRange);
        }
    }, [initialParameters.referenceRange]);

    useEffect(() => {
        const onKeyDown = event => {
            const command = Object.entries(imageNavigationCommands).find(([, item]) => item.keys.includes(event.code));
            if (!command) {
                return;
            }
            if (!initialParameters.active) {
                return;
            }
            event.preventDefault();
            navigate(command[0]);
        };
        addEventListener('keydown', onKeyDown);
        return () => removeEventListener('keydown', onKeyDown);
    }, [data, index]);

    return h(View, {
        data,
        index,
        error,
        src,
        onOpen: open,
        onNavigate: navigate
    });

    async function open(path) {
        try {
            const nextData = await get('images', 'list', { path });
            const range = initialParameters.range || nextData.images;
            const rangeImages = nextData.images.filter(name => range.includes(name));
            setData({...nextData, images: rangeImages});
            await showImage(nextData.path, rangeImages, 0);
            setError('');
        } catch (error) {
            setError(error.message);
        }
    }

    async function openSelectedImage(selectedImagePath) {
        const separator = selectedImagePath.lastIndexOf('/');
        const path = separator < 0 ? '' : selectedImagePath.slice(0, separator);
        const name = separator < 0 ? selectedImagePath : selectedImagePath.slice(separator + 1);
        try {
            const nextData = await get('images', 'list', { path });
            const nextIndex = nextData.images.indexOf(name);
            if (nextIndex < 0) {
                throw Error(`Not an image: ${selectedImagePath}`);
            }
            setData(nextData);
            await showImage(nextData.path, nextData.images, nextIndex);
            setError('');
        } catch (error) {
            setError(error.message);
        }
    }

    async function openReferenceRange(referenceRange) {
        try {
            const nextData = await get('images', 'list', { path: referenceRange.path });
            const firstIndex = nextData.images.indexOf(referenceRange.refStart);
            const lastIndex = nextData.images.indexOf(referenceRange.refFinish);
            if (firstIndex < 0 || lastIndex < firstIndex) {
                throw Error(`Invalid Reference range: ${referenceRange.refStart}..${referenceRange.refFinish}`);
            }
            const rangeImages = nextData.images.slice(firstIndex, lastIndex + 1);
            setData({...nextData, images: rangeImages});
            await showImage(nextData.path, rangeImages, 0);
            setError('');
        } catch (error) {
            setError(error.message);
        }
    }

    function navigate(command) {
        if (data.images.length === 0) {
            return;
        }
        let nextIndex = index;
        if (command === 'previous') {
            nextIndex = (index + data.images.length - 1) % data.images.length;
        } else if (command === 'next') {
            nextIndex = (index + 1) % data.images.length;
        } else if (command === 'first') {
            nextIndex = 0;
        } else if (command === 'last') {
            nextIndex = data.images.length - 1;
        }
        showImage(data.path, data.images, nextIndex).catch(error => setError(error.message));
    }

    async function showImage(path, images, nextIndex) {
        if (!images[nextIndex]) {
            setIndex(0);
            setSrc('');
            return;
        }
        const currentTransition = ++transitionNumber.current;
        const nextSrc = `${url('images', 'content', {path: [path, images[nextIndex]].filter(Boolean).join('/')})}&position=${nextIndex}`;
        await preloadImage(nextSrc);
        if (currentTransition !== transitionNumber.current) {
            return;
        }
        setIndex(nextIndex);
        setSrc(nextSrc);
    }

    function preloadImage(nextSrc) {
        return new Promise((resolve, reject) => {
            const image = new Image();
            image.onload = resolve;
            image.onerror = () => reject(Error('Cannot load image'));
            image.src = nextSrc;
        });
    }
}
