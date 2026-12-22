import { h } from 'preact';
import { dynamicFieldKind } from '@app-framework/dynamic-commands.js';

// A form of one dynamic command: values are {fieldName: string}, onChange(fieldName, value), onSubmit().
// A field with values (labels of 0..N-1) is a list next to the button, hidden when there is only one value.
export function DynamicCommandForm({ command, values, disabled, onChange, onSubmit }) {
    const fields = (command.fields || []).filter(field => !field.values || field.values.length > 1);
    return <section class="dynamic-command">
        <button class="dynamic-command__button" type="button" disabled={disabled} onClick={onSubmit}>{command.name}</button>
        {fields.map(field => <label key={field.name} class="dynamic-command__field">
            {field.values
                ? <select aria-label={field.name} value={values[field.name] ?? '0'}
                    onChange={event => onChange(field.name, event.currentTarget.value)}>
                    {field.values.map((label, index) => <option key={label} value={String(index)}>{label}</option>)}
                </select>
                : dynamicFieldKind(field.type) === 'boolean'
                ? <><input type="checkbox" checked={values[field.name] === 'true'}
                    onChange={event => onChange(field.name, String(event.currentTarget.checked))} /> {field.name}</>
                : <input aria-label={`${field.name}, ${field.type}`} placeholder={field.optional ? `${field.name}?` : field.name}
                    inputMode={dynamicFieldKind(field.type) === 'number' ? 'decimal' : undefined}
                    value={values[field.name] ?? ''} onInput={event => onChange(field.name, event.currentTarget.value)} />}
        </label>)}
        <small class="dynamic-command__details">
            {command.description || ''}
            {fields.length > 0 && ` · ${fields.map(field => `${field.name}: ${field.values ? 'list' : field.type}${field.optional ? '?' : ''}`).join(', ')}`}
        </small>
    </section>;
}
