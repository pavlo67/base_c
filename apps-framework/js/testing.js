import { readFileSync } from 'node:fs';
import { parse } from 'yaml';
import Ajv from 'ajv/dist/2020.js';
import { expect } from 'vitest';

const DYNAMIC_COMMANDS_CONTRACT = new URL('./dynamic-commands.yaml', import.meta.url);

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
        const validator = compileSchema(ajv, contract, schema);
        expect(validator(data), JSON.stringify(validator.errors)).toBe(true);
    }
}

// body: the request body, validated by the endpoint body schema; undefined for an endpoint without body
export async function post(file, base, action, body) {
    const contract = parse(readFileSync(file, 'utf8'));
    const spec = contract.endpoints[`POST /${action}`];
    const ajv = new Ajv();
    const request = {method: 'POST'};
    if (spec.body) {
        const validator = compileSchema(ajv, contract, spec.body);
        expect(validator(body), JSON.stringify(validator.errors)).toBe(true);
        request.headers = {'Content-Type': 'application/json'};
        request.body = JSON.stringify(body);
    } else {
        expect(body, `POST /${action} has no body`).toBeUndefined();
    }
    const response = await fetch(`${base}/api/${contract.component}/${action}`, request);
    expect(response.status).toBe(200);
    if (!spec.response) {
        expect(await response.text()).toBe('');
        return;
    }
    const data = await response.json();
    const responseValidator = compileSchema(ajv, contract, spec.response);
    expect(responseValidator(data), JSON.stringify(responseValidator.errors)).toBe(true);
    return data;
}

// the running backend of a frontend-only application (app_test() passes APP_BASE_URL)
export function externalBase() {
    const base = process.env.APP_BASE_URL;
    if (!base) {
        throw Error('[externalBase()] ERROR: APP_BASE_URL is required');
    }
    return base;
}

// A client of the dynamic commands endpoints (dynamic-commands.yaml) of the API component
export function dynamicCommandsClient(base, component) {
    const contract = parse(readFileSync(DYNAMIC_COMMANDS_CONTRACT, 'utf8'));
    const ajv = new Ajv();
    const validateList = ajv.compile(contract.endpoints['GET /commands'].response);
    const validateBody = ajv.compile(contract.endpoints['POST /command'].body);

    return {
        // the validated command list
        async commands() {
            const response = await fetch(`${base}/api/${component}/commands`);
            expect(response.status).toBe(200);
            const data = await response.json();
            expect(validateList(data), JSON.stringify(validateList.errors)).toBe(true);
            return data;
        },
        // body: the request body, sent as is when validate is false (negative tests); returns {status, text}
        async send(body, validate = true) {
            if (validate) {
                expect(validateBody(body), JSON.stringify(validateBody.errors)).toBe(true);
            }
            const response = await fetch(`${base}/api/${component}/command`, {
                method: 'POST',
                headers: {'Content-Type': 'application/json'},
                body: JSON.stringify(body)
            });
            return {status: response.status, text: await response.text()};
        }
    };
}

// checks the standard error response: a 4xx/5xx status with the {code, message} JSON object
export function expectErrorResponse(result, status) {
    expect(result.status).toBe(status);
    const error = JSON.parse(result.text);
    expect(typeof error.code).toBe('string');
    expect(typeof error.message).toBe('string');
}

// compiles an endpoint schema with the contract top-level $defs: $ref "#/$defs/<Name>" resolves to the contract shared types
function compileSchema(ajv, contract, schema) {
    return ajv.compile(contract.$defs ? {...schema, $defs: contract.$defs} : schema);
}
