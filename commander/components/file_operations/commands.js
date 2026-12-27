// the bottom bar of a host component (files, viewer); keys are event.code values; quick: the Ctrl layer (Ctrl+key runs without a dialog)
export const operationCommands = {
    view: {keys: ['F3'], key: 'F3', label: 'View'},
    edit: {keys: ['F4'], key: 'F4', label: 'Edit'},
    copy: {keys: ['F5'], key: 'F5', label: 'Copy'},
    move: {keys: ['F6'], key: 'F6', label: 'Move', quick: 'Quick move'},
    create: {keys: ['F7'], key: 'F7', label: 'New'},
    remove: {keys: ['F8'], key: 'F8', label: 'Delete'}
};

// the dialogs; keys are event.key values
export const dialogCommands = {
    confirm: {keys: ['Enter'], label: 'OK'},
    cancel: {keys: ['Escape'], label: 'Cancel'}
};

// the operation dialogs: title, confirming button, the endpoint of a per-item operation
export const dialogKinds = {
    copy: {title: 'Copy', button: 'Copy', endpoint: 'copy', past: 'copied'},
    move: {title: 'Move', button: 'Move', endpoint: 'move', past: 'moved'},
    create: {title: 'New', button: 'Create'},
    remove: {title: 'Delete', button: 'Delete', endpoint: 'delete', past: 'deleted'}
};
