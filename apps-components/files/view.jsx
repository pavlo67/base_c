import { Path } from '../../apps-framework/js/path.jsx';

export function View({ data, error, selectedIndex, showingReferences, details, active, onActivate, onMoveSelection, onSelect }) {
    const parentOffset = data.path ? 1 : 0;
    return (
        <>
            {error && <p class="error">{error}</p>}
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
                <div class={showingReferences ? 'references-list' : ''}><table>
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
                {showingReferences && <ReferenceDetails details={details} />}
            </section>
        </>
    );
}

function ReferenceDetails({ details }) {
    function startResize(event) {
        const container = event.currentTarget.parentElement;
        const list = container.previousElementSibling;
        const onMove = moveEvent => {
            const bounds = container.parentElement.getBoundingClientRect();
            list.style.height = `${Math.max(120, moveEvent.clientY - bounds.top)}px`;
        };
        const onUp = () => {
            removeEventListener('pointermove', onMove);
            removeEventListener('pointerup', onUp);
        };
        addEventListener('pointermove', onMove);
        addEventListener('pointerup', onUp);
    }
    return <section class="reference-split">
        <div class="reference-split__divider" onPointerDown={startResize} />
        <section class="reference-details-panel">
            {details.map(detail => <div>{detail[0]} / {detail[1]} / {detail[2]}</div>)}
        </section>
    </section>;
}
