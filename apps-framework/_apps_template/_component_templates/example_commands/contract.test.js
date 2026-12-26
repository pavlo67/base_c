import { beforeAll, it, expect } from 'vitest';
import { dynamicCommandsClient, expectErrorResponse, externalBase } from '@app-framework/testing.js';

const LOG_PREFIX = '[example_commands]';
let api, list;

beforeAll(async () => {
    const component = process.env.APP_API_COMPONENT;
    if (!component) {
        throw Error(`${LOG_PREFIX} ERROR: APP_API_COMPONENT is required`);
    }
    console.log(`${LOG_PREFIX} backend ${externalBase()}, component ${component}`);
    api = dynamicCommandsClient(externalBase(), component);
    list = await api.commands();
    console.log(`${LOG_PREFIX} ${list.messages.length} commands, base_index ${list.base_index}`);
});

it('lists commands with unique ids and names', () => {
    expect(list.messages.length).toBeGreaterThan(0);
    expect(new Set(list.messages.map(command => command.id)).size).toBe(list.messages.length);
    expect(new Set(list.messages.map(command => command.name)).size).toBe(list.messages.length);
});

it('rejects an unknown command id', async () => {
    const unknownId = Math.max(...list.messages.map(command => command.id)) + 1;
    console.log(`${LOG_PREFIX} send unknown id ${unknownId}`);
    expectErrorResponse(await api.send({message: {id: unknownId}}), 400);
});

it('rejects a body without message', async () => {
    console.log(`${LOG_PREFIX} send body without message`);
    expectErrorResponse(await api.send({id: list.messages[0].id}, false), 400);
});
