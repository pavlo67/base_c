import { h } from 'preact';
import { useEffect, useState } from 'preact/hooks';
import { dynamicCommandMessage, loadDynamicCommands, sendDynamicCommand } from '@app-framework/dynamic-commands.js';
import { View } from './view.jsx';

// initialParameters: component — the API namespace of the dynamic commands;
// hiddenCommands — names not shown; onResponse(command, response) — called after a successful command
export function Controller({ initialParameters = {} }) {
    const component = initialParameters.component;
    const hiddenCommands = initialParameters.hiddenCommands || [];
    const [commands, setCommands] = useState([]);
    const [error, setError] = useState('');
    const [values, setValues] = useState({});
    const [results, setResults] = useState({});
    const [sending, setSending] = useState(null);

    useEffect(() => { reload(); }, [component]);

    return h(View, {
        commands: commands.filter(command => !hiddenCommands.includes(command.name)),
        error, values, results, sending,
        onReload: reload,
        onChange: (command, fieldName, value) => setValues(current => ({
            ...current, [command.id]: {...current[command.id], [fieldName]: value}
        })),
        onSubmit: submit
    });

    async function reload() {
        if (!component) {
            setError('[example_commands.Controller()] ERROR: initialParameters.component is required');
            return;
        }
        try {
            setCommands((await loadDynamicCommands(component)).messages);
            setError('');
        } catch (failure) {
            setCommands([]);
            setError(failure.message);
        }
    }

    async function submit(command) {
        setSending(command.id);
        try {
            const response = await sendDynamicCommand(component, dynamicCommandMessage(command, values[command.id] || {}));
            setResults(current => ({...current, [command.id]: {success: true, text: response === null ? 'OK' : JSON.stringify(response, null, 2)}}));
            initialParameters.onResponse?.(command, response);
        } catch (failure) {
            setResults(current => ({...current, [command.id]: {success: false, text: failure.message}}));
        } finally {
            setSending(null);
        }
    }
}
