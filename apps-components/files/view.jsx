export function View({ data, error, onOpen, onReferences, onImageOpen, onUp, showingReferences }) {
    return (
        <>
            <header>File viewer</header>
            {error && <p class="error">{error}</p>}
            <section class="nc">
                <div>/{data.path}</div>
                <table>
                    <thead>
                        <tr><th>Name</th><th>Size</th></tr>
                    </thead>
                    <tbody>
                        {data.path && (
                            <tr tabIndex={0} onClick={onUp} onKeyDown={event => {
                                if (event.key === 'Enter') { onUp(); }
                            }}>
                                <td>..</td><td>UP</td>
                            </tr>
                        )}
                        {data.entries.map(entry => (
                            <tr key={entry.name}
                                tabIndex={entry.directory || entry.references ? 0 : undefined}
                                onClick={() => {
                                    if (entry.directory) { onOpen(entry.name); }
                                    if (entry.references) { onReferences(entry.name); }
                                }}
                                onDblClick={() => {
                                    if (!showingReferences && !entry.directory && !entry.references && isImageFilename(entry.name) && onImageOpen) {
                                        onImageOpen([data.path, entry.name].filter(Boolean).join('/'));
                                    }
                                }}
                                onKeyDown={event => {
                                    if (event.key === 'Enter' && entry.directory) { onOpen(entry.name); }
                                    if (event.key === 'Enter' && entry.references) { onReferences(entry.name); }
                                }}>
                                <td class={entry.directory || entry.references ? 'openable' : ''}>{entry.directory ? '/' : ''}{entry.name}</td>
                                {showingReferences ? <td class="reference-details">type: {entry.type}{'\n'}info: {entry.info}{'\n'}refs: {entry.refs.map(range => `${range.baseRef} | ${range.refStart} | ${range.refFinish}`).join('\n')}</td>
                                    : <td>{entry.directory ? 'DIR' : entry.size}</td>}
                            </tr>
                        ))}
                    </tbody>
                </table>
            </section>
        </>
    );
}

function isImageFilename(name) {
    return ['.gif', '.jpeg', '.jpg', '.png', '.webp'].some(extension => name.toLowerCase().endsWith(extension));
}
