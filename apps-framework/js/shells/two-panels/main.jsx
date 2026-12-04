import { h } from 'preact';
import { useCallback, useRef, useState } from 'preact/hooks';
import { appComponents } from '@app-components';

const MINIMUM_PANEL_PERCENT = 20;

export function loadComponent(name, parameters = {}) {
    const Component = appComponents[name];
    if (!Component) {
        throw Error(`Unknown application component: ${name}`);
    }
    return h(Component, parameters);
}

export function Shell() {
    const [leftName, rightName] = Object.keys(appComponents);
    const [leftWidth, setLeftWidth] = useState(50);
    const [selectedImagePath, setSelectedImagePath] = useState('');
    const panelsRef = useRef(null);
    const onDividerPointerDown = useCallback(event => {
        event.preventDefault();
        const onPointerMove = moveEvent => {
            const bounds = panelsRef.current.getBoundingClientRect();
            const percent = (moveEvent.clientX - bounds.left) * 100 / bounds.width;
            setLeftWidth(Math.max(MINIMUM_PANEL_PERCENT, Math.min(100 - MINIMUM_PANEL_PERCENT, percent)));
        };
        const onPointerUp = () => {
            removeEventListener('pointermove', onPointerMove);
            removeEventListener('pointerup', onPointerUp);
        };
        addEventListener('pointermove', onPointerMove);
        addEventListener('pointerup', onPointerUp);
    }, []);

    return <section class="two-panels" ref={panelsRef}>
        <div class="two-panels__panel" style={{width: `${leftWidth}%`}}>
            {loadComponent(leftName, {initialParameters: {onImageOpen: setSelectedImagePath}})}
        </div>
        <div class="two-panels__divider" onPointerDown={onDividerPointerDown} />
        <div class="two-panels__panel" style={{width: `${100 - leftWidth}%`}}>
            {loadComponent(rightName, {initialParameters: {selectedImagePath, deferLoad: true}})}
        </div>
    </section>;
}
