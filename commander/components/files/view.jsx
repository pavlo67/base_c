import { h } from 'preact';
import { useEffect, useRef } from 'preact/hooks';
import { Path } from '@app-framework/path.jsx';
import { CommandBar, DialogFrame, OperationDialog } from '@components/file_operations/view.jsx';
import { dialogCommands } from '@components/file_operations/commands.js';
import { markCommands } from './commands.js';
import './style.css';

export function View({ data, selectedIndex, showingReferences, active, onActivate, onActivateIndex, onMoveSelection, onSelect, onCommandKey,
    onCommand, enabledCommands, marked, markedSummary, onToggleMark, operations, dialogOpen,
    maskDialog, onMaskDialogChange, onMaskDialogConfirm, onMaskDialogCancel,
    referencesListHeight, onReferenceDividerPointerDown, referenceComponents, referenceParameters }) {
    const section = useRef(null);
    // an activated panel takes the keyboard focus (Tab, a closed viewer, a closed dialog)
    useEffect(() => { if (active && !dialogOpen && section.current && !section.current.contains(document.activeElement)) { section.current.focus(); } }, [active]);
    useEffect(() => { if (active && !dialogOpen && section.current) { section.current.focus(); } }, [dialogOpen]);
    const maskInput = useRef(null);
    const parentOffset = data.path ? 1 : 0;
    const reference = showingReferences ? data.entries[selectedIndex - parentOffset] : null;
    const ReferenceComponent = reference ? referenceComponents[reference.type] : null;
    return (
        <>
            <section class={`nc ${active ? 'nc--active' : ''}`} ref={section} tabIndex={0} onKeyDown={event => {
                if (dialogOpen && dialogCommands.cancel.keys.includes(event.key)) {
                    event.preventDefault();
                    operations.cancel();
                    onMaskDialogCancel();
                }
                if (!active || dialogOpen) {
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
                {active && <CommandBar enabled={enabledCommands} onCommand={onCommand} />}
                <OperationDialog operations={operations} />
                {maskDialog && <DialogFrame title={markCommands[maskDialog.kind].title} confirmLabel={markCommands[maskDialog.kind].button} focusRef={maskInput}
                    onConfirm={onMaskDialogConfirm} onCancel={onMaskDialogCancel}>
                    <label class="operations-dialog__text">Mask:</label>
                    <input ref={maskInput} class="operations-dialog__input" value={maskDialog.value}
                        onInput={event => onMaskDialogChange({value: event.currentTarget.value})} />
                    <label class="operations-dialog__choice">
                        <input type="checkbox" checked={maskDialog.filesOnly} onChange={event => onMaskDialogChange({filesOnly: event.currentTarget.checked})} /> Files only
                    </label>
                </DialogFrame>}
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

