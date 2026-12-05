export function url(component, action, query = {}) {
    return `/api/${component}/${action}?${new URLSearchParams(query)}`;
}

export async function get(component, action, query) {
    const response = await fetch(url(component, action, query));
    if (response.status !== 200) {
        throw Error((await response.json()).message);
    }
    return response.json();
}

export async function post(component, action, body) {
    const response = await fetch(`/api/${component}/${action}`, {
        method: 'POST',
        headers: {'Content-Type': 'application/json'},
        body: JSON.stringify(body)
    });
    if (response.status !== 200) {
        throw Error((await response.json()).message);
    }
    return response.json();
}
