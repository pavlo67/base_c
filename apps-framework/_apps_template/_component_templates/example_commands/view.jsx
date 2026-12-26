import { h } from 'preact';
import { DynamicCommandForm } from '@app-framework/dynamic-command-form.jsx';
import './style.css';

export function View({ commands, error, values, results, sending, onReload, onChange, onSubmit }) {
    return <section class="example-commands">
        <header>
            <button type="button" onClick={onReload}>Reload commands</button>
        </header>
        {error && <p class="error">{error}</p>}
        {commands.map(command => <div key={command.id}>
            <DynamicCommandForm command={command} values={values[command.id] || {}} disabled={sending !== null}
                onChange={(fieldName, value) => onChange(command, fieldName, value)} onSubmit={() => onSubmit(command)} />
            {results[command.id] && <pre class={`example-commands__result ${results[command.id].success ? '' : 'error'}`}>{results[command.id].text}</pre>}
        </div>)}
    </section>;
}
