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
