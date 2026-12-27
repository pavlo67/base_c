import { h } from 'preact';
import { useState } from 'preact/hooks';
import { renderApp } from '@app-framework/app.jsx';
import { TwoPanels } from '@app-framework/shells/two-panels.jsx';
import { Controller as Files } from '@components/files/controller.js';
import { Controller as Viewer } from '@components/viewer/controller.js';

// a panel shows files or a viewer; files stays mounted under a viewer, so closing the viewer returns it as it was;
// a linked viewer follows the files of the other panel and moves its selection;
// the other directory of an operation (quick move goes there): for files, the files of the other panel, shown or hidden;
// for a linked viewer, the files hidden under it; for an unlinked viewer, the files of the other panel
const INITIAL_PANELS = {left: {mode: 'files', linked: false}, right: {mode: 'files', linked: false}};
const EMPTY_REQUESTS = {left: null, right: null};

renderApp(<V />);

function V() {
    const [panels, setPanels] = useState(INITIAL_PANELS);
    const [viewerRequests, setViewerRequests] = useState(EMPTY_REQUESTS);
    const [filesOpenRequests, setFilesOpenRequests] = useState(EMPTY_REQUESTS);
    const [filesSelectRequests, setFilesSelectRequests] = useState(EMPTY_REQUESTS);
    const [filesRefreshRequests, setFilesRefreshRequests] = useState(EMPTY_REQUESTS);
    const [viewerRefreshRequests, setViewerRefreshRequests] = useState(EMPTY_REQUESTS);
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
                    otherDirectory: directories[other],
                    onDirectoryChange: path => setDirectories(current => ({...current, [side]: path})),
                    onChanged: change => refreshOthers('files', side, change),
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
                refreshRequest: viewerRefreshRequests[side],
                otherDirectory: panel.linked ? directories[side] : directories[other],
                onChanged: change => refreshOthers('viewer', side, change),
                onClose: () => setPanels(current => ({...current, [side]: {mode: 'files', linked: false}})),
                onFileChange: path => {
                    if (panel.linked) {
                        setFilesSelectRequests(current => ({...current, [other]: request(path)}));
                    }
                }
            }} />}
        </>;
    }

    // after an operation every files and viewer but the originating one rereads its directory;
    // change: {targetPath, currentPath}: the last copied or moved entry and the file a viewer shows now become selections where they are listed
    function refreshOthers(originKind, originSide, change) {
        const selects = [change.targetPath, change.currentPath].filter(Boolean);
        const others = sides => Object.fromEntries(['left', 'right'].map(side => [side, sides.includes(side) ? {selects, id: Date.now() + Math.random()} : null]));
        setFilesRefreshRequests(current => ({...current, ...withoutNull(others(['left', 'right'].filter(side => originKind !== 'files' || side !== originSide)))}));
        setViewerRefreshRequests(current => ({...current, ...withoutNull(others(['left', 'right'].filter(side => originKind !== 'viewer' || side !== originSide)))}));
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

function withoutNull(requests) {
    return Object.fromEntries(Object.entries(requests).filter(([, value]) => value));
}

function otherSide(side) {
    return side === 'left' ? 'right' : 'left';
}

// a new object for every request, so that the same path is requested again
function request(path) {
    return {path, id: Date.now() + Math.random()};
}
