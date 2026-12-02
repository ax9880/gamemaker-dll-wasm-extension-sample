let minesInstance = null;

// Overrides the locateFile function because GameMaker puts the .wasm
// in the "assets/" folder
minesModule({
    locateFile: (path, prefix) => prefix + "assets/" + path
}).then(
    instance => {
        minesInstance = instance;
    },
    error => {
        minesInstance = null;

        console.error("Failed to initialize mines.wasm: ", error);
    }
)

let internalSeedPtr = 0;
let internalBufferPtr = 0;

let outputBufferPtr = 0;
let outputBufferSize = 0;

/**
 * Indicates if the module is ready.
 * 
 * We have to wait for the module to download, because if we use async functions
 * instead, you may have issues with invalid pointers when the GameMaker calls
 * finish and clean up before the Javascript calls finish.
 * 
 * @returns true if wasm module instance was loaded.
 */
function minesIsReady() {
    return minesInstance != null;
}

function minesSetSeed(seedPtr, seedSize) {
    // GameMaker passes the address as a string like "0x1234..."
    const seedAddress = parseInt(seedPtr, 16);
    const seedBytes = globalThis.Module.HEAP8.slice(seedAddress, seedAddress + seedSize);

    // Frees the previous pointer in case it was not freed before
    if (internalSeedPtr != 0) {
        minesInstance._free(internalSeedPtr);

        internalSeedPtr = 0;
    }

    // The pointer that GameMaker provides is in the memory space of its own
    // runner.wasm, which is different from the memory space of this module, so
    // we need to create a new buffer in our WebAssembly module and copy the
    // data to this new buffer.
    // Creates a new buffer in the memory of the this module
    internalSeedPtr = minesInstance._malloc(seedSize);

    if (internalSeedPtr == 0) {
        minesInstance._mines_set_seed(null, 0);

        console.error("Failed to allocate internal seed buffer");

        return;
    }

    // Copies the bytes to the given memory address
    minesInstance.HEAP8.set(seedBytes, internalSeedPtr);

    minesInstance._mines_set_seed(internalSeedPtr, seedSize);
}

function minesSetOutputBuffer(bufferPtr, bufferSize) {
    const bufferAddress = parseInt(bufferPtr, 16);

    outputBufferPtr = bufferAddress;
    outputBufferSize = bufferSize;

    const bufferBytes = globalThis.Module.HEAP8.slice(bufferAddress, bufferAddress + bufferSize);

    if (internalBufferPtr != 0) {
        minesInstance._free(internalBufferPtr);

        internalBufferPtr = 0;
    }

    internalBufferPtr = minesInstance._malloc(bufferSize);

    if (internalBufferPtr == 0) {
        minesInstance._mines_set_output_buffer(null, 0);

        console.error("Failed to allocate internal output buffer");

        return;
    }

    minesInstance.HEAP8.set(bufferBytes, internalBufferPtr);

    minesInstance._mines_set_output_buffer(internalBufferPtr, bufferSize);
}

function minesGenerateBoard(width, height, mineCount, xPos, yPos, isNoGuess) {
    const result = minesInstance._mines_generate_board(width, height, mineCount, xPos, yPos, isNoGuess);

    // Copy the result to the output buffer. Read it from the memory of mines.wasm
    const bufferBytes = minesInstance.HEAP8.slice(internalBufferPtr, internalBufferPtr + outputBufferSize);

    globalThis.Module.HEAP8.set(bufferBytes, outputBufferPtr);

    return result;
}

function minesFreeBuffers() {
    minesInstance._free(internalSeedPtr);
    internalSeedPtr = 0;

    minesInstance._free(internalBufferPtr);
    internalBufferPtr = 0;
}