import { h } from 'preact';
import { useEffect, useRef } from 'preact/hooks';
import { Path } from '@app-framework/path.jsx';
import { fileCommands, dialogCommands, dialogKinds } from './commands.js';
import './style.css';

export function View({ data, selectedIndex, showingReferences, active, onActivate, onActivateIndex, onMoveSelection, onSelect, onCommandKey,
    marked, markedSummary, onToggleMark, dialog, onDialogChange, onDialogConfirm, onDialogCancel,
    referencesListHeight, onReferenceDividerPointerDown, referenceComponents, referenceParameters }) {
    const section = useRef(null);
    // an activated panel takes the keyboard focus (Tab, a closed viewer, a closed dialog)
    useEffect(() => { if (active && !dialog && section.current && !section.current.contains(document.activeElement)) { section.current.focus(); } }, [active]);
    useEffect(() => { if (active && !dialog && section.current) { section.current.focus(); } }, [!dialog]);
    const parentOffset = data.path ? 1 : 0;
    const reference = showingReferences ? data.entries[selectedIndex - parentOffset] : null;
    const ReferenceComponent = reference ? referenceComponents[reference.type] : null;
    return (
        <>
            <section class={`nc ${active ? 'nc--active' : ''}`} ref={section} tabIndex={0} onKeyDown={event => {
                if (dialog && dialogCommands.cancel.keys.includes(event.key)) {
                    event.preventDefault();
                    onDialogCancel();
                }
                if (!active || dialog) {
                    return;
                }
                if (onCommandKey(event)) {
                    event.preventDefault();
                } else if (event.key === 'ArrowUp') {
                    event.preventDefault();
                    onMoveSelection(-1);
                } else if (event.key === 'ArrowDown') {
                    event.preventDefault();
                    onMoveSelection(1);
                } else if (event.key === 'Enter') {
                    event.preventDefault();
                    onActivate(event.ctrlKey);
                }
            }}>
                <span class="nc__path"><Path path={data.absolutePath || '/'} /></span>
                <div class={showingReferences ? 'references-list' : 'nc__list'} style={showingReferences ? {'--references-list-height': `${referencesListHeight}%`} : {}}><table>
                    <thead>
                        <tr><th>Name</th><th>{showingReferences ? 'Reference' : 'Size'}</th></tr>
                    </thead>
                    <tbody>
                        {data.path && <tr class={selectedIndex === 0 ? 'selected' : ''}
                            onClick={event => {
                                selectByClick(event, 0);
                            }} onDblClick={() => onActivateIndex(0, false)}>
                            <td class="openable">..</td><td>UP</td>
                        </tr>}
                        {data.entries.map((entry, index) => <tr key={entry.name}
                            class={`${selectedIndex === index + parentOffset ? 'selected' : ''} ${marked.has(entry.name) ? 'marked' : ''}`}
                            onClick={event => {
                                selectByClick(event, index + parentOffset);
                            }} onDblClick={() => onActivateIndex(index + parentOffset, false)}>
                            <td class={entry.directory || entry.references ? 'openable' : ''}>{entry.directory ? '/' : ''}{entry.name}</td>
                            {showingReferences ? <td class="reference-details">type: {entry.type}{'\n'}info: {entry.info}{'\n'}refs: {entry.refs.map(range => `${range.baseRef} | ${range.refStart} | ${range.refFinish}`).join('\n')}</td>
                                : <td>{entry.directory ? 'DIR' : entry.size}</td>}
                        </tr>)}
                    </tbody>
                </table></div>
                {ReferenceComponent && <section class="reference-split">
                    <div class="reference-split__divider" onPointerDown={onReferenceDividerPointerDown} />
                    <section class="reference-details-panel"><ReferenceComponent initialParameters={{...referenceParameters, referenceFilePath: data.path, reference}} /></section>
                </section>}
                {markedSummary && <div class="nc__summary">{markedSummary}</div>}
                {active && <footer class="nc__commands">
                    {Object.entries(fileCommands).map(([name, command]) => <span key={name}
                        class={`nc__command ${command.enabled ? '' : 'nc__command--disabled'}`}
                        title={`${command.label} (${command.key})`}
                        onClick={() => { if (command.enabled) { onCommandKey({code: command.keys[0]}); } }}>
                        <span class="nc__command-key">{command.key}</span>
                        <span class="nc__command-label">{command.label}</span>
                    </span>)}
                </footer>}
                {dialog && <Dialog dialog={dialog} items={dialog.items} onChange={onDialogChange} onConfirm={onDialogConfirm} onCancel={onDialogCancel} />}
            </section>
        </>
    );

    // Ctrl+click activates the row in the other panel, Shift+click toggles its mark
    function selectByClick(event, index) {
        section.current.focus();
        if (event.ctrlKey) {
            onActivateIndex(index, true);
        } else {
            if (event.shiftKey) {
                onToggleMark(index);
            }
            onSelect(index);
        }
    }
}

// a modal dialog over the panel: Enter confirms, Escape cancels; its keys do not reach the panel, the panels shell or the viewer
function Dialog({ dialog, items, onChange, onConfirm, onCancel }) {
    const kind = dialogKinds[dialog.kind];
    const focused = useRef(null);
    // focus on opening and again after a failed run (its disabled controls had lost the focus)
    useEffect(() => { if (!dialog.running) { focused.current?.focus(); focused.current?.select?.(); } }, [dialog.kind, dialog.running]);
    const subject = items.length === 1 ? `"${items[0]}"` : `${items.length} items`;
    const directories = dialog.kind === 'remove' ? dialog.directoryCount : 0;
    // a press outside the dialog keeps the focus inside it
    return <div class="nc__dialog-backdrop" onMouseDown={event => { if (event.target === event.currentTarget) { event.preventDefault(); } }}>
        <div class={`nc__dialog ${dialog.kind === 'remove' ? 'nc__dialog--danger' : ''}`} onKeyDown={event => {
            event.stopPropagation();
            if (dialogCommands.confirm.keys.includes(event.key)) {
                // Enter on a focused button presses that button (Cancel cancels), elsewhere it confirms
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
            <div class="nc__dialog-title">{kind.title}</div>
            {(dialog.kind === 'copy' || dialog.kind === 'move') && <>
                <label class="nc__dialog-text">{kind.title} {subject} to:</label>
                <input ref={focused} class="nc__dialog-input" value={dialog.value} disabled={dialog.running}
                    onInput={event => onChange({value: event.currentTarget.value})} />
            </>}
            {dialog.kind === 'remove' && <div class="nc__dialog-text">
                Delete {subject}{directories ? ` (${directories === 1 && items.length === 1 ? 'a directory' : `${directories} ${directories === 1 ? 'directory' : 'directories'}`} with all contents)` : ''}?
            </div>}
            {dialog.kind === 'create' && <>
                <div class="nc__dialog-choice">
                    {['directory', 'file'].map(createKind => <label key={createKind}>
                        <input type="radio" name="nc-create-kind" checked={dialog.createKind === createKind} disabled={dialog.running}
                            onChange={() => onChange({createKind})} /> {createKind === 'directory' ? 'Directory' : 'File'}
                    </label>)}
                </div>
                <label class="nc__dialog-text">Name:</label>
                <input ref={focused} class="nc__dialog-input" value={dialog.value} disabled={dialog.running}
                    onInput={event => onChange({value: event.currentTarget.value})} />
            </>}
            {(dialog.kind === 'markByMask' || dialog.kind === 'unmarkByMask') && <>
                <label class="nc__dialog-text">Mask:</label>
                <input ref={focused} class="nc__dialog-input" value={dialog.value}
                    onInput={event => onChange({value: event.currentTarget.value})} />
                <label class="nc__dialog-choice">
                    <input type="checkbox" checked={dialog.filesOnly} onChange={event => onChange({filesOnly: event.currentTarget.checked})} /> Files only
                </label>
            </>}
            {dialog.progress && dialog.running && <div class="nc__dialog-text">{dialog.progress}</div>}
            {dialog.error && <div class="nc__dialog-error">{dialog.error}</div>}
            <div class="nc__dialog-buttons">
                <button ref={dialog.kind === 'remove' ? focused : null} disabled={dialog.running} onClick={onConfirm}>{kind.button}</button>
                <button disabled={dialog.running} onClick={onCancel}>{dialogCommands.cancel.label}</button>
            </div>
        </div>
    </div>;
}
