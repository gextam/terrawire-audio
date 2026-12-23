// Starts one of the two engines, which are C++ compiled to WebAssembly. Works in pages, workers and audio worklets.

const nothing = () => 0;                                                // they never print anything

/** @param code  the bytes of the .wasm file, or a module made of them
    Returns the functions of the engine and `at (place, count)`, a view of its memory as numbers. */
export function startEngine (code)
{
    const module = code instanceof WebAssembly.Module ? code : new WebAssembly.Module (code);
    const needs = {};
    for (const { module: from, name } of WebAssembly.Module.imports (module)) (needs[from] ??= {})[name] = nothing;
    const { exports } = new WebAssembly.Instance (module, needs);
    exports._initialize();
    return { ...exports, at: (place, count) => new Float32Array (exports.memory.buffer, place, count),
                         bytes: (place, count) => new Uint8Array (exports.memory.buffer, place, count) };
}
