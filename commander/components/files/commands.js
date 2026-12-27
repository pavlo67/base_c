// the bottom bar of an active files panel; keys are event.code values; a command without enabled is shown, but its key is not intercepted
export const fileCommands = {
    view: {keys: ['F3'], key: 'F3', label: 'View', enabled: true},
    edit: {keys: ['F4'], key: 'F4', label: 'Edit'},
    copy: {keys: ['F5'], key: 'F5', label: 'Copy', enabled: true},
    move: {keys: ['F6'], key: 'F6', label: 'Move', enabled: true},
    create: {keys: ['F7'], key: 'F7', label: 'New', enabled: true},
    remove: {keys: ['F8'], key: 'F8', label: 'Delete', enabled: true}
};

// marking; keys are event.key values (the main keyboard and the numeric keypad give the same characters), used without Ctrl/Alt/Meta;
// Shift+click toggles the mark of the clicked row
export const markCommands = {
    toggle: {keys: ['Insert'], label: 'Mark / unmark and move down (Insert, Shift+click)'},
    markByMask: {keys: ['+'], label: 'Mark by mask (+)'},
    unmarkByMask: {keys: ['-'], label: 'Unmark by mask (-)'},
    invert: {keys: ['*'], label: 'Invert the marks of files (*)'}
};

// the dialogs of the commands; keys are event.key values
export const dialogCommands = {
    confirm: {keys: ['Enter'], label: 'OK'},
    cancel: {keys: ['Escape'], label: 'Cancel'}
};

// the dialogs: title, confirming button, the endpoint of a per-item operation
export const dialogKinds = {
    copy: {title: 'Copy', button: 'Copy', endpoint: 'copy', past: 'copied'},
    move: {title: 'Move', button: 'Move', endpoint: 'move', past: 'moved'},
    create: {title: 'New', button: 'Create'},
    remove: {title: 'Delete', button: 'Delete', endpoint: 'delete', past: 'deleted'},
    markByMask: {title: 'Mark', button: 'Mark'},
    unmarkByMask: {title: 'Unmark', button: 'Unmark'}
};
