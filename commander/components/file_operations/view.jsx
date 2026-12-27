import { useEffect, useRef, useState } from 'preact/hooks';
import { operationCommands, dialogCommands, dialogKinds } from './commands.js';
import './style.css';

// The bottom bar; enabled: {command name: true}; while Ctrl is held it shows the Ctrl layer (quick move);
// onCommand(name, quick)
export function CommandBar({ enabled, onCommand }) {
    const [ctrl, setCtrl] = useState(false);
    useEffect(() => {
        const onKey = event => setCtrl(event.ctrlKey);
        const onBlur = () => setCtrl(false);
        addEventListener('keydown', onKey);
        addEventListener('keyup', onKey);
        addEventListener('blur', onBlur);
        return () => {
            removeEventListener('keydown', onKey);
            removeEventListener('keyup', onKey);
            removeEventListener('blur', onBlur);
        };
    }, []);
    return <footer class="operations-bar">
        {Object.entries(operationCommands).map(([name, command]) => {
            const available = enabled[name] && (!ctrl || command.quick);
            const label = ctrl ? command.quick || command.label : command.label;
            return <span key={name} class={`operations-bar__command ${available ? '' : 'operations-bar__command--disabled'}`}
                title={command.quick ? `${command.label} (${command.key}), ${command.quick} without a dialog (Ctrl+${command.key})` : `${command.label} (${command.key})`}
                onClick={event => { if (enabled[name] && (!event.ctrlKey || command.quick)) { onCommand(name, event.ctrlKey && Boolean(command.quick)); } }}>
                <span class="operations-bar__key">{command.key}</span>
                <span class="operations-bar__label">{label}</span>
            </span>;
        })}
    </footer>;
}

// A modal dialog over its host (a positioned container): Enter confirms (on a focused button: presses it), Escape cancels;
// its keys reach neither the host, the panels shell nor window listeners; focusRef: the element focused on opening and after a failed run
export function DialogFrame({ title, danger, confirmLabel, running, error, progress, focusRef, onConfirm, onCancel, children }) {
    const confirmButton = useRef(null);
    const focused = focusRef || confirmButton;
    useEffect(() => { if (!running) { focused.current?.focus(); focused.current?.select?.(); } }, [running]);
    // a press outside the dialog keeps the focus inside it
    return <div class="operations-dialog-backdrop" onMouseDown={event => { if (event.target === event.currentTarget) { event.preventDefault(); } }}>
        <div class={`operations-dialog ${danger ? 'operations-dialog--danger' : ''}`} onKeyDown={event => {
            event.stopPropagation();
            if (dialogCommands.confirm.keys.includes(event.key)) {
                event.preventDefault();
                if (event.target.tagName === 'BUTTON') {
                    event.target.click();
                } else {
                    onConfirm();
                }
            } else if (dialogCommands.cancel.keys.includes(event.key)) {
                event.preventDefault();
                onCancel();
            }
        }}>
            <div class="operations-dialog__title">{title}</div>
            {children}
            {progress && running && <div class="operations-dialog__text">{progress}</div>}
            {error && <div class="operations-dialog__error">{error}</div>}
            <div class="operations-dialog__buttons">
                <button ref={confirmButton} disabled={running} onClick={onConfirm}>{confirmLabel}</button>
                <button disabled={running} onClick={onCancel}>{dialogCommands.cancel.label}</button>
            </div>
        </div>
    </div>;
}

// the dialog of useFileOperations(): operations = its result
export function OperationDialog({ operations }) {
    const dialog = operations.dialog;
    const input = useRef(null);
    if (!dialog) {
        return null;
    }
    const kind = dialogKinds[dialog.kind];
    const items = dialog.items;
    const subject = items.length === 1 ? `"${items[0].name}"` : `${items.length} items`;
    const directories = dialog.directoryCount || 0;
    return <DialogFrame title={kind.title} danger={dialog.kind === 'remove'} confirmLabel={kind.button} running={dialog.running} error={dialog.error}
        progress={dialog.progress} focusRef={dialog.kind === 'remove' ? null : input} onConfirm={operations.confirm} onCancel={operations.cancel}>
        {(dialog.kind === 'copy' || dialog.kind === 'move') && <>
            <label class="operations-dialog__text">{kind.title} {subject} to:</label>
            <input ref={input} class="operations-dialog__input" value={dialog.value} disabled={dialog.running}
                onInput={event => operations.change({value: event.currentTarget.value})} />
        </>}
        {dialog.kind === 'remove' && <div class="operations-dialog__text">
            Delete {subject}{directories ? ` (${directories === 1 && items.length === 1 ? 'a directory' : `${directories} ${directories === 1 ? 'directory' : 'directories'}`} with all contents)` : ''}?
        </div>}
        {dialog.kind === 'create' && <>
            <div class="operations-dialog__choice">
                {['directory', 'file'].map(createKind => <label key={createKind}>
                    <input type="radio" checked={dialog.createKind === createKind} disabled={dialog.running}
                        onChange={() => operations.change({createKind})} /> {createKind === 'directory' ? 'Directory' : 'File'}
                </label>)}
            </div>
            <label class="operations-dialog__text">Name:</label>
            <input ref={input} class="operations-dialog__input" value={dialog.value} disabled={dialog.running}
                onInput={event => operations.change({value: event.currentTarget.value})} />
        </>}
    </DialogFrame>;
}
