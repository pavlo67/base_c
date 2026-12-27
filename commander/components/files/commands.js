// marking; keys are event.key values (the main keyboard and the numeric keypad give the same characters), used without Ctrl/Alt/Meta;
// Shift+click toggles the mark of the clicked row
export const markCommands = {
    toggle: {keys: ['Insert'], label: 'Mark / unmark and move down (Insert, Shift+click)'},
    markByMask: {keys: ['+'], label: 'Mark by mask (+)', title: 'Mark', button: 'Mark'},
    unmarkByMask: {keys: ['-'], label: 'Unmark by mask (-)', title: 'Unmark', button: 'Unmark'},
    invert: {keys: ['*'], label: 'Invert the marks of files (*)'}
};
