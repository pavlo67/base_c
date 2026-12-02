import { render } from 'preact';
import { Controller } from '@component/controller.js';
import './style.css';

render(
    <main>
        <Controller />
    </main>,
    document.getElementById('app')
);
