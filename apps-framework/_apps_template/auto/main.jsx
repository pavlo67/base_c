import { h } from 'preact';
import { renderApp } from '@app-framework/app.jsx';
import { SinglePanel } from '@app-framework/shells/single-panel.jsx';
import { Controller as ExampleFiles } from '@components/example_files/controller.js';

renderApp(<Auto />);

function Auto() {
    return <SinglePanel>
        <ExampleFiles initialParameters={{path: new URLSearchParams(location.search).get('path') || ''}} />
    </SinglePanel>;
}
