import { useEffect, useRef, useState } from 'preact/hooks';

const CHARACTER_WIDTH = 8;

export function Path({ path }) {
    const container = useRef(null);
    const [expanded, setExpanded] = useState(false);
    const [maximumLength, setMaximumLength] = useState(path.length);

    useEffect(() => {
        const observer = new ResizeObserver(entries => {
            setMaximumLength(Math.max(8, Math.floor(entries[0].contentRect.width / CHARACTER_WIDTH)));
        });
        observer.observe(container.current);
        return () => observer.disconnect();
    }, []);

    return <span class="path" ref={container}>
        {expanded ? <span class="path__full"><code>{path}</code><button class="path__close" type="button"
            aria-label="Close path" onClick={() => setExpanded(false)}>×</button></span>
            : <button class="path__short" type="button" onClick={() => setExpanded(true)}>{abbreviatePath(path, maximumLength)}</button>}
    </span>;
}

function abbreviatePath(path, maximumLength) {
    if (path.length <= maximumLength) {
        return path;
    }
    const headLength = Math.ceil((maximumLength - 3) / 2);
    const tailLength = Math.floor((maximumLength - 3) / 2);
    return `${path.slice(0, headLength)}...${path.slice(-tailLength)}`;
}
