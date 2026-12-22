import { post } from '@app-framework/http.js';

// returns the moved file path
export async function moveFile(source, targetDirectory) {
    return (await post('transfer', 'move', {source, targetDirectory})).path;
}
