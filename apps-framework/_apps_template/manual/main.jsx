import { h } from 'preact';
import { renderApp } from '@app-framework/app.jsx';
import { SinglePanel } from '@app-framework/shells/single-panel.jsx';
import { Controller as Files } from '@components/files/controller.js';

renderApp(<ExampleManual />);

function ExampleManual() {
    return <SinglePanel>
        <Files initialParameters={{path: new URLSearchParams(location.search).get('path') || ''}} />
    </SinglePanel>;
}
