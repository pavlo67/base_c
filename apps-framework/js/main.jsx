import { render } from 'preact';
import { Shell } from '@app-shell/main.jsx';
import '@app-style';

render(
    <main>
        <Shell />
    </main>,
    document.getElementById('app')
);
