import { createContext, h, render } from 'preact';
import { useContext, useEffect, useRef, useState } from 'preact/hooks';
import '@app-style';

const backendCheckIntervalMs = 3000;
const BACKEND_HEALTH_PATH = '/api/health';
// the backend session: 0 at the start, incremented each time the backend becomes available again after its absence
const BackendSessionContext = createContext(0);

export function renderApp(content) {
    render(
        <main>
            <App>{content}</App>
        </main>,
        document.getElementById('app')
    );
}

// The backend session for components: an effect that depends on it reloads the backend state after the backend
// restart (e.g. useEffect(reload, [component, backendSession])).
export function useBackendSession() {
    return useContext(BackendSessionContext);
}

function App({ children }) {
    const [backendAvailable, setBackendAvailable] = useState(true);
    const [backendSession, setBackendSession] = useState(0);
    const availableRef = useRef(true);

    useEffect(() => {
        let active = true;
        const updateAvailability = available => {
            if (!active) { return; }
            if (available && !availableRef.current) {
                setBackendSession(session => session + 1);
            }
            availableRef.current = available;
            setBackendAvailable(available);
        };
        const checkBackend = async () => {
            try {
                const response = await fetch(BACKEND_HEALTH_PATH, {cache: 'no-store'});
                updateAvailability(response.status === 200);
            } catch {
                updateAvailability(false);
            }
        };
        checkBackend();
        const interval = setInterval(checkBackend, backendCheckIntervalMs);
        return () => {
            active = false;
            clearInterval(interval);
        };
    }, []);

    return <BackendSessionContext.Provider value={backendSession}>
        {!backendAvailable && <p class="backend-warning">Backend is unavailable</p>}
        {children}
    </BackendSessionContext.Provider>;
}
