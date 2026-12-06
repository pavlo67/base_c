import { h } from 'preact';
import { appReferenceComponents } from '@app-components';
import { Path } from '../../apps-framework/js/path.jsx';

export function View({ data, error, selectedIndex, showingReferences, active, onActivate, onMoveSelection, onSelect,
    referencesListHeight, onReferenceDividerPointerDown, onErrorClose, referenceParameters }) {
    const parentOffset = data.path ? 1 : 0;
    const reference = showingReferences ? data.entries[selectedIndex - parentOffset] : null;
    const ReferenceComponent = reference ? appReferenceComponents[reference.type] : null;
    return (
        <>
            {error && <section class="error error--closable">{error.message}<button onClick={onErrorClose}>×</button></section>}
            <section class="nc" tabIndex={0} onKeyDown={event => {
                if (!active) {
                    return;
                }
                if (event.key === 'ArrowUp') {
                    event.preventDefault();
                    onMoveSelection(-1);
                } else if (event.key === 'ArrowDown') {
                    event.preventDefault();
                    onMoveSelection(1);
                } else if (event.key === 'Enter') {
                    event.preventDefault();
                    onActivate();
                }
            }}>
                <span class="nc__path"><Path path={data.absolutePath || '/'} /></span>
                <div class={showingReferences ? 'references-list' : ''} style={showingReferences ? {'--references-list-height': `${referencesListHeight}%`} : {}}><table>
                    <thead>
                        <tr><th>Name</th><th>{showingReferences ? 'Reference' : 'Size'}</th></tr>
                    </thead>
                    <tbody>
                        {data.path && <tr class={selectedIndex === 0 ? 'selected' : ''}
                            onClick={event => {
                                onSelect(0);
                                event.currentTarget.closest('.nc').focus();
                            }} onDblClick={onActivate}>
                            <td class="openable">..</td><td>UP</td>
                        </tr>}
                        {data.entries.map((entry, index) => <tr key={entry.name}
                            class={selectedIndex === index + parentOffset ? 'selected' : ''}
                            onClick={event => {
                                onSelect(index + parentOffset);
                                event.currentTarget.closest('.nc').focus();
                            }} onDblClick={onActivate}>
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
            </section>
        </>
    );
}
