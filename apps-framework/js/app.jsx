import { h, render } from 'preact';
import { useEffect, useState } from 'preact/hooks';
import '@app-style';

const backendCheckIntervalMs = 3000;

export function renderApp(content) {
    render(
        <main>
            <App>{content}</App>
        </main>,
        document.getElementById('app')
    );
}

function App({ children }) {
    const [backendAvailable, setBackendAvailable] = useState(true);

    useEffect(() => {
        let active = true;
        const checkBackend = async () => {
            try {
                await fetch('/api/', {cache: 'no-store'});
                if (active) { setBackendAvailable(true); }
            } catch {
                if (active) { setBackendAvailable(false); }
            }
        };
        checkBackend();
        const interval = setInterval(checkBackend, backendCheckIntervalMs);
        return () => {
            active = false;
            clearInterval(interval);
        };
    }, []);

    return <>
        {!backendAvailable && <p class="backend-warning">Backend is unavailable</p>}
        {children}
    </>;
}
