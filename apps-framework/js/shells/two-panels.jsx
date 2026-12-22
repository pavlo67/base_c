import { h } from 'preact';
import { useCallback, useEffect, useRef, useState } from 'preact/hooks';

const MINIMUM_PANEL_PERCENT = 20;
const FORM_FIELD_TAGS = ['INPUT', 'TEXTAREA', 'SELECT'];

// left and right are render functions: active => panel content; initialActive: 'left' (default) or 'right'
export function TwoPanels({ left, right, initialActive = 'left' }) {
    const [leftWidth, setLeftWidth] = useState(50);
    const [activePanel, setActivePanel] = useState(initialActive);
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
        if (event.key === 'Tab' && !isFormField(event.target)) {
            event.preventDefault();
            setActivePanel(panel => panel === 'left' ? 'right' : 'left');
        }
    }}>
        <div class={`two-panels__panel ${activePanel === 'left' ? 'active' : ''}`} style={{width: `${leftWidth}%`}}
            onPointerDown={() => setActivePanel('left')}>
            {left ? left(activePanel === 'left') : null}
        </div>
        <div class="two-panels__divider" onPointerDown={onDividerPointerDown} />
        <div class={`two-panels__panel ${activePanel === 'right' ? 'active' : ''}`} style={{width: `${100 - leftWidth}%`}}
            onPointerDown={() => setActivePanel('right')}>
            {right ? right(activePanel === 'right') : null}
        </div>
    </section>;
}

// Tab inside a form field keeps its standard focus navigation
function isFormField(element) {
    return FORM_FIELD_TAGS.includes(element.tagName) || element.isContentEditable;
}
