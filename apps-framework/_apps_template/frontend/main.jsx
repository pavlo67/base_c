import { h } from 'preact';
import { renderApp } from '@app-framework/app.jsx';
import { SinglePanel } from '@app-framework/shells/single-panel.jsx';
import { Controller as ExampleCommands } from '@components/example_commands/controller.js';

// the API component of the external backend
const API_COMPONENT = 'example';

renderApp(<Frontend />);

function Frontend() {
    return <SinglePanel>
        <ExampleCommands initialParameters={{component: API_COMPONENT}} />
    </SinglePanel>;
}
