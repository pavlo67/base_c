import { h } from 'preact';
import { dynamicFieldKind } from '@app-framework/dynamic-commands.js';

// A form of one dynamic command: values are {fieldName: string}, onChange(fieldName, value), onSubmit()
export function DynamicCommandForm({ command, values, disabled, onChange, onSubmit }) {
    const fields = command.fields || [];
    return <section class="dynamic-command">
        <button class="dynamic-command__button" type="button" disabled={disabled} onClick={onSubmit}>{command.name}</button>
        {fields.map(field => <label key={field.name} class="dynamic-command__field">
            {dynamicFieldKind(field.type) === 'boolean'
                ? <><input type="checkbox" checked={values[field.name] === 'true'}
                    onChange={event => onChange(field.name, String(event.currentTarget.checked))} /> {field.name}</>
                : <input aria-label={`${field.name}, ${field.type}`} placeholder={field.optional ? `${field.name}?` : field.name}
                    inputMode={dynamicFieldKind(field.type) === 'number' ? 'decimal' : undefined}
                    value={values[field.name] ?? ''} onInput={event => onChange(field.name, event.currentTarget.value)} />}
        </label>)}
        <small class="dynamic-command__details">
            {command.description || ''}
            {fields.length > 0 && ` · ${fields.map(field => `${field.name}: ${field.type}${field.optional ? '?' : ''}`).join(', ')}`}
        </small>
    </section>;
}
