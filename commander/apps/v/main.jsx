import { h } from 'preact';
import { useState } from 'preact/hooks';
import { renderApp } from '@app-framework/app.jsx';
import { TwoPanels } from '@app-framework/shells/two-panels.jsx';
import { Controller as Files } from '@components/files/controller.js';
import { Controller as Viewer } from '@components/viewer/controller.js';

// a panel shows files or a viewer; files stays mounted under a viewer, so closing the viewer returns it as it was;
// a linked viewer follows the files of the other panel and moves its selection
const INITIAL_PANELS = {left: {mode: 'files', linked: false}, right: {mode: 'files', linked: false}};
const EMPTY_REQUESTS = {left: null, right: null};

renderApp(<V />);

function V() {
    const [panels, setPanels] = useState(INITIAL_PANELS);
    const [viewerRequests, setViewerRequests] = useState(EMPTY_REQUESTS);
    const [filesOpenRequests, setFilesOpenRequests] = useState(EMPTY_REQUESTS);
    const [filesSelectRequests, setFilesSelectRequests] = useState(EMPTY_REQUESTS);
    const [filesRefreshRequests, setFilesRefreshRequests] = useState(EMPTY_REQUESTS);
    const [directories, setDirectories] = useState({left: '', right: ''});

    return <TwoPanels left={active => renderPanel('left', active)} right={active => renderPanel('right', active)} />;

    function renderPanel(side, active) {
        const panel = panels[side];
        const other = otherSide(side);
        return <>
            <div style={{display: panel.mode === 'files' ? 'contents' : 'none'}}>
                <Files initialParameters={{
                    active: active && panel.mode === 'files',
                    openRequest: filesOpenRequests[side],
                    selectRequest: filesSelectRequests[side],
                    refreshRequest: filesRefreshRequests[side],
                    // the default target of copy and move: the directory of the other panel when it shows files
                    otherDirectory: panels[other].mode === 'files' ? directories[other] : '',
                    onDirectoryChange: path => setDirectories(current => ({...current, [side]: path})),
                    onChanged: () => setFilesRefreshRequests(current => ({...current, [other]: request('')})),
                    onViewerOpen: (path, inOther) => openViewer(inOther ? other : side, path, inOther),
                    onDirectoryOpenOther: path => {
                        setPanels(current => ({...current, [other]: {mode: 'files', linked: false}}));
                        setFilesOpenRequests(current => ({...current, [other]: request(path)}));
                    },
                    onSelectionChange: path => {
                        if (panels[other].mode === 'viewer' && panels[other].linked) {
                            setViewerRequests(current => ({...current, [other]: request(path)}));
                        }
                    }
                }} />
            </div>
            {panel.mode === 'viewer' && <Viewer initialParameters={{
                active,
                openRequest: viewerRequests[side],
                onClose: () => setPanels(current => ({...current, [side]: {mode: 'files', linked: false}})),
                onFileChange: path => {
                    if (panel.linked) {
                        setFilesSelectRequests(current => ({...current, [other]: request(path)}));
                    }
                }
            }} />}
        </>;
    }

    // a viewer opened over its own files unlinks a viewer of the other panel, whose files is hidden now
    function openViewer(side, path, linked) {
        const other = otherSide(side);
        setPanels(current => ({
            ...current,
            [side]: {mode: 'viewer', linked},
            [other]: linked || current[other].mode !== 'viewer' ? current[other] : {...current[other], linked: false}
        }));
        setViewerRequests(current => ({...current, [side]: request(path)}));
    }
}

function otherSide(side) {
    return side === 'left' ? 'right' : 'left';
}

// a new object for every request, so that the same path is requested again
function request(path) {
    return {path, id: Date.now() + Math.random()};
}
