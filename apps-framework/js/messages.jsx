import { createContext } from 'preact';
import { useCallback, useContext, useRef, useState } from 'preact/hooks';

const MessagesContext = createContext(null);

export function MessagesProvider({ children }) {
    const [messages, setMessages] = useState([]);
    const [open, setOpen] = useState(true);
    const nextMessageId = useRef(0);
    const addMessage = useCallback((level, text) => {
        const message = {id: nextMessageId.current++, level, text};
        setMessages(current => [...current, message]);
        setOpen(true);
    }, []);
    const value = {
        info: text => addMessage('info', text),
        warning: text => addMessage('warning', text),
        error: text => addMessage('error', text)
    };

    return <MessagesContext.Provider value={value}>
        <section class="messages-host">
            {messages.length > 0 && (open
                ? <section class="messages" aria-label="Messages">
                    <header class="messages__header">
                        <strong>Messages ({messages.length})</strong>
                        <button type="button" aria-label="Close messages" onClick={() => setOpen(false)}>×</button>
                    </header>
                    <div class="messages__list">
                        {messages.map(message => <p key={message.id} class={`messages__item messages__item--${message.level}`}>{message.text}</p>)}
                    </div>
                </section>
                : <button class="messages__open" type="button" onClick={() => setOpen(true)}>Messages ({messages.length})</button>)}
            {children}
        </section>
    </MessagesContext.Provider>;
}

export function useMessages() {
    const messages = useContext(MessagesContext);
    if (!messages) {
        throw Error('useMessages() requires MessagesProvider');
    }
    return messages;
}
