import { createContext, h, render } from 'preact';
import { useContext, useEffect, useRef, useState } from 'preact/hooks';
import '@app-style';

const backendCheckIntervalMs = 3000;
const BACKEND_HEALTH_PATH = '/api/health';
// the health request also waits in the backend connection queue: no answer in time means "not responding"
const BACKEND_HEALTH_TIMEOUT_MS = 3000;
const BACKEND_STATE = {available: 'available', unavailable: 'unavailable', notResponding: 'notResponding'};
const BACKEND_WARNINGS = {
    [BACKEND_STATE.unavailable]: 'Backend is unavailable: no connection to the server (stopped or restarting).',
    [BACKEND_STATE.notResponding]: `Backend is not responding: no answer to the health check within ${BACKEND_HEALTH_TIMEOUT_MS / 1000} s. `
        + 'The server is running but overloaded or stuck; requests may be delayed.'
};
// Vite: a lazily loaded bundle file is missing, i.e. the open page belongs to a replaced distribution
const PRELOAD_ERROR_EVENT = 'vite:preloadError';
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
    const [backendState, setBackendState] = useState(BACKEND_STATE.available);
    const [backendSession, setBackendSession] = useState(0);
    const [frontendOutdated, setFrontendOutdated] = useState(false);
    const availableRef = useRef(true);

    // the page is not reloaded by itself: the user may still have unsaved input
    useEffect(() => {
        const onPreloadError = event => {
            event.preventDefault();
            setFrontendOutdated(true);
        };
        addEventListener(PRELOAD_ERROR_EVENT, onPreloadError);
        return () => removeEventListener(PRELOAD_ERROR_EVENT, onPreloadError);
    }, []);

    useEffect(() => {
        let active = true;
        let checking = false;
        const updateState = state => {
            if (!active) { return; }
            const available = state === BACKEND_STATE.available;
            if (available && !availableRef.current) {
                setBackendSession(session => session + 1);
            }
            availableRef.current = available;
            setBackendState(state);
        };
        const checkBackend = async () => {
            if (checking) { return; }
            checking = true;
            try {
                const response = await fetch(BACKEND_HEALTH_PATH,
                    {cache: 'no-store', signal: AbortSignal.timeout(BACKEND_HEALTH_TIMEOUT_MS)});
                updateState(response.status === 200 ? BACKEND_STATE.available : BACKEND_STATE.unavailable);
            } catch (error) {
                updateState(error.name === 'TimeoutError' ? BACKEND_STATE.notResponding : BACKEND_STATE.unavailable);
            } finally {
                checking = false;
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
        {backendState !== BACKEND_STATE.available && <p class="backend-warning">{BACKEND_WARNINGS[backendState]}</p>}
        {frontendOutdated && <p class="backend-warning">The frontend was rebuilt: <button type="button"
            onClick={() => location.reload()}>Reload the page</button></p>}
        {children}
    </BackendSessionContext.Provider>;
}
