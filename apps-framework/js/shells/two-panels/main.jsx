import { h } from 'preact';
import { useCallback, useEffect, useRef, useState } from 'preact/hooks';
import { appComponents, appComponentSlots } from '@app-components';

const MINIMUM_PANEL_PERCENT = 20;

export function loadComponent(name, parameters = {}) {
    if (!name) {
        return null;
    }
    const Component = appComponents[name];
    if (!Component) {
        throw Error(`Unknown application component: ${name}`);
    }
    return h(Component, parameters);
}

export function Shell() {
    const [leftName, rightName] = appComponentSlots;
    const [leftWidth, setLeftWidth] = useState(50);
    const [activePanel, setActivePanel] = useState('left');
    const [selectedViewerPath, setSelectedViewerPath] = useState('');
    const [viewerReplacement, setViewerReplacement] = useState(null);
    const [viewerMove, setViewerMove] = useState(null);
    const panelsRef = useRef(null);
    useEffect(() => {
        const main = document.querySelector('main');
        main.classList.add('two-panels-main');
        return () => main.classList.remove('two-panels-main');
    }, []);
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

    return <section class="two-panels" ref={panelsRef} onKeyDown={event => {
        if (event.key === 'Tab') {
            event.preventDefault();
            setActivePanel(panel => panel === 'left' ? 'right' : 'left');
        }
    }}>
        <div class={`two-panels__panel ${activePanel === 'left' ? 'active' : ''}`} style={{width: `${leftWidth}%`}}
            onPointerDown={() => setActivePanel('left')}>
            {loadComponent(leftName, {initialParameters: {
                active: activePanel === 'left',
                onViewerOpen: path => {
                    setSelectedViewerPath(path);
                },
                viewerReplaceList: (items, index, pickerEnabled, seriesKey) => {
                    setSelectedViewerPath('');
                    setViewerReplacement({items, index, pickerEnabled, seriesKey, id: Date.now()});
                },
                viewerMove
            }})}
        </div>
        <div class="two-panels__divider" onPointerDown={onDividerPointerDown} />
        <div class={`two-panels__panel ${activePanel === 'right' ? 'active' : ''}`} style={{width: `${100 - leftWidth}%`}}
            onPointerDown={() => setActivePanel('right')}>
            {loadComponent(rightName, {initialParameters: {
                active: activePanel === 'right', selectedViewerPath, viewerReplacement,
                onIndexChange: (seriesKey, itemKey) => setViewerMove({seriesKey, itemKey}), deferLoad: true
            }})}
        </div>
    </section>;
}
