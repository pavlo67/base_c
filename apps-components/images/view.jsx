export function View({ data, index, error, src, onOpen, onPrev, onNext }) {
    return (
        <>
            <header>
                Image viewer
                <form onSubmit={event => {
                    event.preventDefault();
                    onOpen(event.currentTarget.elements.path.value);
                }}>
                    <input name="path" placeholder="Relative directory" />
                    <button>Open</button>
                </form>
            </header>
            {error && <p class="error">{error}</p>}
            <header>
                <button disabled={index === 0} onClick={onPrev}>← Previous</button>
                <button disabled={index + 1 >= data.images.length} onClick={onNext}>Next →</button>
                <span>{data.images.length ? index + 1 : 0}/{data.images.length} {data.images[index]}</span>
            </header>
            {src ? <img class="photo" src={src} alt={data.images[index]} /> : <p>No images</p>}
        </>
    );
}
