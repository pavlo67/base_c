import { h } from 'preact';
import { exampleFilesCommands } from './commands.js';
import './style.css';

export function View({ data, error, onCommand, onEntryOpen }) {
    return <section class="example-files">
        <header>
            <span class="example-files__path">/{data.path}</span>
            {Object.values(exampleFilesCommands).map(item => <button type="button" key={item.command}
                onClick={() => onCommand(item.command)}>{item.label}</button>)}
        </header>
        {error && <p class="error">{error}</p>}
        <table>
            <tbody>
                {data.entries.map(entry => <tr key={entry.name} onDblClick={() => onEntryOpen(entry)}>
                    <td class={entry.directory ? 'example-files__directory' : ''}>{entry.directory ? '/' : ''}{entry.name}</td>
                    <td>{entry.directory ? 'DIR' : entry.size}</td>
                </tr>)}
            </tbody>
        </table>
    </section>;
}
