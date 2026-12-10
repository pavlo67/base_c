import { imageNavigationCommands } from './commands.js';
import { Path } from '../../apps-framework/js/path.jsx';

export function View({ data, index, error, content, actions, pickerEnabled, onOpenFile, onNavigate, onAction }) {
    return <>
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
        {error && <p class="error">{error}</p>}
        {data.images[index] && <header class="image-path"><Path path={data.images[index].path || `${data.absolutePath}/${data.images[index]}`} /></header>}
        <Content content={content} />
    </>;
}

function Content({ content }) {
    if (content.textMode) { return <pre class={`viewer-text viewer-text--${content.textMode}`}>{content.text}</pre>; }
    if (content.type.startsWith('image/')) { return <img class="photo" src={content.src} alt="Selected file" />; }
    if (content.type.startsWith('video/')) { return <video class="viewer-embedded" src={content.src} controls />; }
    if (content.type === 'application/pdf' || content.type === 'text/html') { return <iframe class="viewer-embedded" src={content.src} title="Selected file" />; }
    return content.src ? <p>Unsupported MIME type: {content.type}</p> : <p>Select a file</p>;
}
