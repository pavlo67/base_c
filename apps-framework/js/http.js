export function url(component, action, query = {}) {
    return `/api/${component}/${action}?${new URLSearchParams(query)}`;
}

export async function get(component, action, query) {
    const response = await fetch(url(component, action, query));
    if (response.status !== 200) {
        throw Error(await errorMessage(response));
    }
    return response.json();
}

// returns the parsed JSON response or null for an empty 200 response
export async function post(component, action, body) {
    const response = await fetch(`/api/${component}/${action}`, {
        method: 'POST',
        headers: {'Content-Type': 'application/json'},
        body: JSON.stringify(body)
    });
    if (response.status !== 200) {
        throw Error(await errorMessage(response));
    }
    const text = await response.text();
    return text ? JSON.parse(text) : null;
}

// the message of the standard JSON error object; any other body is reported as is
async function errorMessage(response) {
    const text = await response.text();
    try {
        const error = JSON.parse(text);
        if (error && typeof error.message === 'string') {
            return error.message;
        }
    } catch {}
    return `HTTP ${response.status}${text ? `: ${text}` : ''}`;
}
