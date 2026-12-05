import { readFileSync } from 'node:fs';
import { parse } from 'yaml';
import Ajv from 'ajv/dist/2020.js';
import { expect } from 'vitest';

export function client(file, base) {
    const contract = parse(readFileSync(file, 'utf8'));
    const ajv = new Ajv();

    return async (action, query = {}) => {
        const spec = contract.endpoints[`GET /${action}`];
        validate(spec.query, query);
        const response = await fetch(
            `${base}/api/${contract.component}/${action}?${new URLSearchParams(query)}`
        );
        expect(response.status).toBe(200);
        if (spec.binary) {
            expect(spec.binary).toContain(response.headers.get('content-type'));
            return new Uint8Array(await response.arrayBuffer());
        }
        if (!spec.response) {
            expect(await response.text()).toBe('');
            return;
        }
        const data = await response.json();
        validate(spec.response, data);
        return data;
    };

    function validate(schema, data) {
        if (!schema) { return; }
        const validator = ajv.compile(schema);
        expect(validator(data), JSON.stringify(validator.errors)).toBe(true);
    }
}

export async function post(file, base, action, body) {
    const contract = parse(readFileSync(file, 'utf8'));
    const spec = contract.endpoints[`POST /${action}`];
    const ajv = new Ajv();
    const validator = ajv.compile(spec.body);
    expect(validator(body), JSON.stringify(validator.errors)).toBe(true);
    const response = await fetch(`${base}/api/${contract.component}/${action}`, {
        method: 'POST',
        headers: {'Content-Type': 'application/json'},
        body: JSON.stringify(body)
    });
    expect(response.status).toBe(200);
    const data = await response.json();
    const responseValidator = ajv.compile(spec.response);
    expect(responseValidator(data), JSON.stringify(responseValidator.errors)).toBe(true);
    return data;
}
