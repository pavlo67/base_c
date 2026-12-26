import { h } from 'preact';
import { useState } from 'preact/hooks';
import { renderApp } from '@app-framework/app.jsx';
import { TwoPanels } from '@app-framework/shells/two-panels.jsx';
import { Controller as Files } from '@components/files/controller.js';
import { Controller as Viewer } from '@components/viewer/controller.js';
import { Controller as DetectionRange } from '@components/detection_range/controller.js';

// DetectionRange is null when the optional detection_range component is unavailable
const referenceComponents = DetectionRange ? {detection_range: DetectionRange} : {};

renderApp(<V />);

function V() {
    const [selectedViewerPath, setSelectedViewerPath] = useState('');
    const [viewerReplacement, setViewerReplacement] = useState(null);
    const [viewerMove, setViewerMove] = useState(null);

    return <TwoPanels
        left={active => <Files initialParameters={{
            active,
            referenceComponents,
            onViewerOpen: path => {
                setSelectedViewerPath(path);
            },
            viewerReplaceList: (items, index, pickerEnabled, seriesKey) => {
                setSelectedViewerPath('');
                setViewerReplacement({items, index, pickerEnabled, seriesKey, id: Date.now()});
            },
            viewerMove
        }} />}
        right={active => <Viewer initialParameters={{
            active,
            selectedViewerPath,
            viewerReplacement,
            onIndexChange: (seriesKey, itemKey) => setViewerMove({seriesKey, itemKey}),
            deferLoad: true
        }} />}
    />;
}
