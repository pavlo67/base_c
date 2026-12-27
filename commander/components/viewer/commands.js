export const imageNavigationCommands = {
    previous: {keys: ['ArrowLeft', 'ArrowUp', 'PageUp', 'Numpad4', 'Numpad8', 'Numpad9'], label: '← Previous'},
    next: {keys: ['ArrowRight', 'ArrowDown', 'PageDown', 'Numpad6', 'Numpad2', 'Numpad3'], label: 'Next →'},
    first: {keys: ['Home', 'Numpad7'], label: 'First'},
    last: {keys: ['End', 'Numpad1'], label: 'Last'}
};

// kind: content kind the setting applies to ('image' or 'text'); keys are event.code values, used without Ctrl/Alt/Meta
export const viewerSettingsCommands = {
    zoomIn: {kind: 'image', keys: ['Equal', 'NumpadAdd'], icon: '⊕', label: 'Zoom in (+, Ctrl+wheel)'},
    zoomOut: {kind: 'image', keys: ['Minus', 'NumpadSubtract'], icon: '⊖', label: 'Zoom out (-, Ctrl+wheel)'},
    zoomFit: {kind: 'image', keys: ['Digit0', 'Numpad0'], icon: '⤢', label: 'Fit to panel (0)'},
    zoomActual: {kind: 'image', keys: ['Digit1'], icon: '1:1', label: 'Actual pixels (1)'},
    interpolation: {kind: 'image', keys: ['KeyI'], icon: '▦', label: 'Interpolation: pixelated / smooth (I)'},
    textWrap: {kind: 'text', keys: ['KeyW'], icon: '↵', label: 'Text wrap: auto / wrap / no wrap (W)'}
};

// shown and handled only when the viewer has a closing callback
export const viewerPanelCommands = {
    close: {keys: ['Escape'], icon: '✕', label: 'Close (Esc)'}
};
