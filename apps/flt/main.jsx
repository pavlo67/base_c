import { h } from 'preact';
import { useEffect, useState } from 'preact/hooks';
import { renderApp } from '@app-framework/app.jsx';
import { get } from '@app-framework/http.js';
import { TwoPanels } from '@app-framework/shells/two-panels.jsx';
import { Controller as Viewer } from '@components/viewer/controller.js';
import { moveFile } from '@components/transfer/client.js';

const fltCommands = {
    filterOff: {keys: ['Ctrl+KeyM', 'Delete'], label: '← off (Ctrl+M / Del)'},
    restore: {keys: ['Ctrl+KeyM'], label: 'restore → (Ctrl+M)'}
};

renderApp(<Flt />);

function Flt() {
    const [state, setState] = useState(null);
    const [error, setError] = useState('');
    const [mainOpenRequest, setMainOpenRequest] = useState(null);
    const [offOpenRequest, setOffOpenRequest] = useState(null);

    useEffect(() => {
        get('flt', 'state').then(setState).catch(failure => setError(failure.message));
    }, []);

    if (error) { return <p class="error">{error}</p>; }
    if (!state) { return <p>Loading...</p>; }

    const filterOff = {
        ...fltCommands.filterOff,
        callback: async (directory, file) => {
            const path = await moveFile(`${directory}/${file}`, state.offDirectory);
            setOffOpenRequest({path, id: Date.now()});
        }
    };
    const restore = {
        ...fltCommands.restore,
        callback: async (directory, file) => {
            const path = await moveFile(`${directory}/${file}`, state.directory);
            setMainOpenRequest({path, id: Date.now()});
        }
    };

    return <TwoPanels
        initialActive="right"
        left={active => <Viewer initialParameters={{
            active,
            directory: state.offDirectory,
            openRequest: offOpenRequest,
            actions: [restore]
        }} />}
        right={active => <Viewer initialParameters={{
            active,
            directory: state.directory,
            openRequest: mainOpenRequest,
            actions: [filterOff]
        }} />}
    />;
}
