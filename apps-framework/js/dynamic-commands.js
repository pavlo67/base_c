import { get, post } from '@app-framework/http.js';

const NUMBER_TYPE_PATTERN = /^(u?int|float)\d*$/;

// the command list of a dynamic commands component (see dynamic-commands.yaml)
export async function loadDynamicCommands(component) {
    return get(component, 'commands');
}

// returns the command-specific JSON response or null for an empty response
export async function sendDynamicCommand(component, message) {
    return post(component, 'command', {message});
}

// 'boolean', 'number' or 'text': the input kind of a command field type
export function dynamicFieldKind(type) {
    if (type === 'boolean') {
        return 'boolean';
    }
    return NUMBER_TYPE_PATTERN.test(type) ? 'number' : 'text';
}

// values: {fieldName: string} as entered; an optional field without a value is omitted, a field with
// values (labels of 0..N-1) defaults to 0
export function dynamicCommandMessage(command, values) {
    const message = {id: command.id};
    for (const field of command.fields || []) {
        const value = values[field.name] ?? (field.values ? '0' : undefined);
        if (field.optional && (value === undefined || value === '')) {
            continue;
        }
        message[field.name] = dynamicFieldValue(field, value ?? '');
    }
    return message;
}

function dynamicFieldValue(field, value) {
    const kind = dynamicFieldKind(field.type);
    if (kind === 'boolean') {
        return value === 'true';
    }
    if (kind === 'number') {
        const number = Number(value);
        if (value === '' || !Number.isFinite(number)) {
            throw Error(`${field.name}: a number is required, got "${value}"`);
        }
        return number;
    }
    return value;
}
