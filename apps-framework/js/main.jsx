import { h, render } from 'preact';
import { useEffect, useState } from 'preact/hooks';
import { Shell } from '@app-shell/main.jsx';
import '@app-style';

const backendCheckIntervalMs = 3000;

function App() {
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
        <Shell />
    </>;
}

render(
    <main>
        <App />
    </main>,
    document.getElementById('app')
);
