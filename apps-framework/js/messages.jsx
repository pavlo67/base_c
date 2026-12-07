import { createContext } from 'preact';
import { useCallback, useContext, useRef, useState } from 'preact/hooks';

const MessagesContext = createContext(null);

export function MessagesProvider({ children }) {
    const [messages, setMessages] = useState([]);
    const [open, setOpen] = useState(true);
    const [size, setSize] = useState({width: 480, height: 0});
    const nextMessageId = useRef(0);
    const addMessage = useCallback((level, text) => {
        const message = {id: nextMessageId.current++, level, text};
        setMessages(current => [...current, message]);
        setOpen(true);
    }, []);
    const updateProgress = useCallback((key, text, value, detail = '') => {
        const id = `progress:${key}`;
        setMessages(current => {
            const message = {id, level: 'progress', text, value, detail};
            const index = current.findIndex(item => item.id === id);
            if (index < 0) {
                return [...current, message];
            }
            return current.map((item, itemIndex) => itemIndex === index ? message : item);
        });
        setOpen(true);
    }, []);
    const value = {
        info: text => addMessage('info', text),
        warning: text => addMessage('warning', text),
        error: text => addMessage('error', text),
        progress: (key, text, value, detail) => updateProgress(key, text, value, detail)
    };

    return <MessagesContext.Provider value={value}>
        <section class="messages-host">
            <section class="messages-anchor">
                {messages.length > 0 && (open
                    ? <section class="messages" aria-label="Messages" style={{width: `${size.width}px`, height: size.height ? `${size.height}px` : undefined}}>
                        <header class="messages__header">
                            <strong>Messages ({messages.length})</strong>
                            <button type="button" aria-label="Close messages" onClick={() => setOpen(false)}>×</button>
                        </header>
                        <div class="messages__list">
                            {messages.map(message => <p key={message.id} class={`messages__item messages__item--${message.level}`}>
                                <span>{message.text}</span>
                                {message.level === 'progress' && <progress value={message.value ?? 0} max="100">{message.value ?? 0}%</progress>}
                                {message.level === 'progress' && message.detail && <code class="messages__detail">{message.detail}</code>}
                            </p>)}
                        </div>
                        <div class="messages__resize" onPointerDown={event => startResize(event, size, setSize)} />
                    </section>
                    : <button class="messages__open" type="button" onClick={() => setOpen(true)}>Messages ({messages.length})</button>)}
            </section>
            {children}
        </section>
    </MessagesContext.Provider>;
}

function startResize(event, size, setSize) {
    event.preventDefault();
    const initialX = event.clientX;
    const initialY = event.clientY;
    const onPointerMove = moveEvent => {
        const width = Math.max(260, Math.min(innerWidth - 20, size.width + initialX - moveEvent.clientX));
        const height = Math.max(110, Math.min(innerHeight - 20, (size.height || 240) + moveEvent.clientY - initialY));
        setSize({width, height});
    };
    const onPointerUp = () => {
        removeEventListener('pointermove', onPointerMove);
        removeEventListener('pointerup', onPointerUp);
    };
    addEventListener('pointermove', onPointerMove);
    addEventListener('pointerup', onPointerUp);
}

export function useMessages() {
    const messages = useContext(MessagesContext);
    if (!messages) {
        throw Error('useMessages() requires MessagesProvider');
    }
    return messages;
}
