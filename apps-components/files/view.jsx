export function View({ data, error, onOpen, onUp }) {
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
                                tabIndex={entry.directory ? 0 : undefined}
                                onClick={() => {
                                    if (entry.directory) { onOpen(entry.name); }
                                }}
                                onKeyDown={event => {
                                    if (event.key === 'Enter' && entry.directory) { onOpen(entry.name); }
                                }}>
                                <td>{entry.directory ? '/' : ''}{entry.name}</td>
                                <td>{entry.directory ? 'DIR' : entry.size}</td>
                            </tr>
                        ))}
                    </tbody>
                </table>
            </section>
        </>
    );
}
