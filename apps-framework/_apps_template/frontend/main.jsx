import { h } from 'preact';
import { renderApp } from '@app-framework/app.jsx';
import { SinglePanel } from '@app-framework/shells/single-panel.jsx';
import { Controller as Commands } from '@components/commands/controller.js';

const API_COMPONENT = 'example';

renderApp(<ExampleFrontend />);

function ExampleFrontend() {
    return <SinglePanel>
        <Commands initialParameters={{component: API_COMPONENT}} />
    </SinglePanel>;
}
