import { useEffect, useLayoutEffect, useRef } from 'preact/hooks';
import { imageNavigationCommands, viewerSettingsCommands, viewerPanelCommands } from './commands.js';
import { Path } from '@app-framework/path.jsx';
import { CommandBar, OperationDialog } from '@components/file_operations/view.jsx';
import './style.css';

const SMOOTH_ICON = '◍';
const TEXT_WRAP_LABELS = {auto: 'auto', wrap: 'wrap', pre: 'no wrap'};

export function View({ data, index, error, content, actions, pickerEnabled, onOpenFile, onNavigate, onAction, kind, settings, scale, textMode, onSetting,
    onViewportResize, onClose, active, operations, enabledCommands, onCommand }) {
    const root = useRef(null);
    // an activated viewer takes the keyboard focus, so that the panels shell keeps receiving Tab
    useEffect(() => { if (active && root.current && !root.current.contains(document.activeElement)) { root.current.focus(); } }, [active]);
    useEffect(() => { if (active && !operations.dialog && root.current) { root.current.focus(); } }, [Boolean(operations.dialog)]);
    const settingsCommands = Object.entries(viewerSettingsCommands).filter(([, command]) => command.kind === kind);
    return <div class={`viewer ${onClose ? 'viewer--closable' : ''}`} ref={root} tabIndex={-1}>
        {onClose && <button class="viewer-close" title={viewerPanelCommands.close.label} onClick={onClose}>{viewerPanelCommands.close.icon}</button>}
        <header>
            {pickerEnabled && <input type="file" onChange={event => onOpenFile(event.currentTarget.files[0])} />}
            <button disabled={!data.images.length} onClick={() => onNavigate('first')}>{imageNavigationCommands.first.label}</button>
            <button disabled={!data.images.length} onClick={() => onNavigate('previous')}>{imageNavigationCommands.previous.label}</button>
            <button disabled={!data.images.length} onClick={() => onNavigate('next')}>{imageNavigationCommands.next.label}</button>
            <button disabled={!data.images.length} onClick={() => onNavigate('last')}>{imageNavigationCommands.last.label}</button>
            {actions.map(action => <button key={action.label} disabled={!data.images.length} onClick={() => onAction(action)}>
                {action.icon ? `${action.icon} ${action.label}` : action.label}
            </button>)}
            <span>{data.images.length ? index + 1 : 0}/{data.images.length} {data.images[index]?.name || data.images[index]}{content.dimensions && ` ${content.dimensions.width} * ${content.dimensions.height}`}</span>
        </header>
        {settingsCommands.length > 0 && <header class="viewer-settings">
            {settingsCommands.map(([name, command]) => <button key={name} title={settingTitle(name, command, settings)} onClick={() => onSetting(name)}>
                {name === 'interpolation' && settings.smooth ? SMOOTH_ICON : command.icon}
            </button>)}
            {kind === 'image' && <span class="viewer-settings__state">{Math.round(scale * 100)}%{settings.zoom === 'fit' ? ' fit' : ''}</span>}
            {kind === 'text' && <span class="viewer-settings__state">{TEXT_WRAP_LABELS[settings.textWrap]}</span>}
        </header>}
        {error && <p class="error">{error}</p>}
        {data.images[index] && <header class="image-path"><Path path={data.images[index].path || `${data.absolutePath}/${data.images[index]}`} /></header>}
        <div class="viewer-content">
            <Content content={content} kind={kind} settings={settings} scale={scale} textMode={textMode} onSetting={onSetting}
                onViewportResize={onViewportResize} />
        </div>
        {active && <CommandBar enabled={enabledCommands} onCommand={onCommand} />}
        <OperationDialog operations={operations} />
    </div>;
}

function Content({ content, kind, settings, scale, textMode, onSetting, onViewportResize }) {
    if (kind === 'text') { return <pre class={`viewer-text viewer-text--${textMode}`}>{content.text}</pre>; }
    if (kind === 'image') {
        return <ImageContent content={content} settings={settings} scale={scale} onSetting={onSetting} onViewportResize={onViewportResize} />;
    }
    if (content.type.startsWith('video/')) { return <video class="viewer-embedded" src={content.src} controls />; }
    if (content.type === 'application/pdf' || content.type === 'text/html') { return <iframe class="viewer-embedded" src={content.src} title="Selected file" />; }
    return content.src ? <p>Unsupported MIME type: {content.type}</p> : <p>Select a file</p>;
}

// keeps the visible center while zooming; Ctrl+wheel zooms instead of the browser
function ImageContent({ content, settings, scale, onSetting, onViewportResize }) {
    const container = useRef(null);
    const center = useRef({x: 0.5, y: 0.5});
    const fit = settings.zoom === 'fit';

    useEffect(() => {
        const observer = new ResizeObserver(entries => {
            const {width, height} = entries[0].contentRect;
            onViewportResize({width, height});
        });
        observer.observe(container.current);
        return () => observer.disconnect();
    }, []);
    useEffect(() => {
        const element = container.current;
        const onWheel = event => {
            if (!event.ctrlKey) { return; }
            event.preventDefault();
            onSetting(event.deltaY < 0 ? 'zoomIn' : 'zoomOut');
        };
        element.addEventListener('wheel', onWheel, {passive: false});
        return () => element.removeEventListener('wheel', onWheel);
    }, [onSetting]);
    useLayoutEffect(() => {
        const element = container.current;
        if (fit) { center.current = {x: 0.5, y: 0.5}; }
        element.scrollLeft = center.current.x * element.scrollWidth - element.clientWidth / 2;
        element.scrollTop = center.current.y * element.scrollHeight - element.clientHeight / 2;
    }, [scale, fit]);

    const imageClass = `viewer-image ${fit ? 'viewer-image--fit' : 'viewer-image--zoomed'} ${settings.smooth ? '' : 'viewer-image--pixelated'}`;
    const style = fit || !content.dimensions ? {} : {width: `${content.dimensions.width * scale}px`, height: `${content.dimensions.height * scale}px`};
    return <div class="viewer-image-viewport" ref={container} onScroll={event => {
        const element = event.currentTarget;
        center.current = {
            x: (element.scrollLeft + element.clientWidth / 2) / element.scrollWidth,
            y: (element.scrollTop + element.clientHeight / 2) / element.scrollHeight
        };
    }}>
        <img class={imageClass} style={style} src={content.src} alt="Selected file" />
    </div>;
}

function settingTitle(name, command, settings) {
    if (name === 'interpolation') { return `${command.label}: ${settings.smooth ? 'smooth' : 'pixelated'}`; }
    if (name === 'textWrap') { return `${command.label}: ${TEXT_WRAP_LABELS[settings.textWrap]}`; }
    return command.label;
}
