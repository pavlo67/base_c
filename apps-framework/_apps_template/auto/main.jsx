import { h } from 'preact';
import { renderApp } from '@app-framework/app.jsx';
import { SinglePanel } from '@app-framework/shells/single-panel.jsx';
import { Controller as Viewer } from '@components/viewer/controller.js';

renderApp(<ExampleAuto />);

function ExampleAuto() {
    return <SinglePanel>
        <Viewer initialParameters={{path: new URLSearchParams(location.search).get('path') || ''}} />
    </SinglePanel>;
}
