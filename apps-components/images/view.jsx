import { imageNavigationCommands } from './commands.js';
import { Path } from '../../apps-framework/js/path.jsx';

export function View({ data, index, error, src, onOpen, onNavigate }) {
    return (
        <>
            <header>
                <form onSubmit={event => {
                    event.preventDefault();
                    onOpen(event.currentTarget.elements.path.value);
                }}>
                    <input name="path" placeholder="Relative directory" />
                    <button>Open</button>
                </form>
                <button disabled={!data.images.length} onClick={() => onNavigate('first')}>{imageNavigationCommands.first.label}</button>
                <button disabled={!data.images.length} onClick={() => onNavigate('previous')}>{imageNavigationCommands.previous.label}</button>
                <button disabled={!data.images.length} onClick={() => onNavigate('next')}>{imageNavigationCommands.next.label}</button>
                <button disabled={!data.images.length} onClick={() => onNavigate('last')}>{imageNavigationCommands.last.label}</button>
                <span>{data.images.length ? index + 1 : 0}/{data.images.length} {data.images[index]}</span>
            </header>
            {error && <p class="error">{error}</p>}
            {data.images[index] && <header class="image-path" style={{marginBottom: 0}}><Path path={`${data.absolutePath}/${data.images[index]}`} /></header>}
            {src ? <img class="photo" src={src} alt={data.images[index]} /> : <p>No images</p>}
        </>
    );
}
