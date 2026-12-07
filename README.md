# GameMaker DLL and Wasm extension sample

This is example code for a GameMaker DLL and web extension (using a WebAssembly (Wasm) module for the latter). The code for both platforms is compiled from the same C files, and the web version has some additional JS glue code to interact with the WebAssembly module. The concrete use case was to create a Minesweeper board generator based on code from [Simon Tatham's Portable Puzzle Collection](https://www.chiark.greenend.org.uk/~sgtatham/puzzles/).

ExtensionTest is a sample GameMaker project that uses this extension. In this repository, its extension/ folder does not contain any compiled files. You can get these from the releases section.

## How to use

1. Download and extract the ZIP file from the releases section.
1. Open your GameMaker project.
1. Right click on Asset Browser > Add Existing
    1. Select the file `extensions/MinesExtension/MinesExtension.yy`.
    1. [Optional] Select the file `scripts/MinesExtensionScript/MinesExtensionScript.yy`.

The prefixes for this extension's functions are `mines_*` (desktop) and `web_mines_*` (web).

On desktop, you can use the extension once your game starts, but on web, you have to wait until the module is ready, by calling the `web_mines_is_ready()` function periodically and checking the result.
```c
// In a step event or something similar
if (os_type == os_gxgames)
{
    if (web_mines_is_ready())
    {
        // Set a flag / Do something with the result
    }
}
```

If you imported the utility script, call the function `generate_board()` like so when the player clicks on a tile:
```c
randomise();

// Board parameters
var width = 5;
var height = 4;
var mine_count = 5;

// Tile clicked by the player (get this from gameplay input)
var x_pos = 3;
var y_pos = 2;

var is_no_guess = true;

var output_array = []

// Call the script
var is_successful = generate_board(width, height, mine_count, x_pos, y_pos, is_no_guess, output_array);

if (is_successful)
{
    // Do something with the output array
}
else
{
    // Try again / check parameters / check if extension is ready
}

// The utility function manages the memory, you don't need to free any buffers
```

Given the parameters above the output array will have 20 elements and it would look like this:
```
10001110000000001000
```

Split into rows (`*` is where player clicked, but it has the value 0):
```
10001
11000
000*0
01000
```

If you don't add the script, see the documentation for `mines_generate_board()`, and remember to free the buffers and call `web_mines_free_buffers()` (on web) afterwards.

## How it works

This extension generates a Minesweeper board using Simon Tatham's generator for [Mines](https://www.chiark.greenend.org.uk/~sgtatham/puzzles/js/mines.html). You can pass a flag to generate a board that can be solved without guessing. The extension's main logic is contained in [mines.c](./mines-extension/mines/src/mines.c), which is based on the original file, but I removed code related to drawing and other functions not related to board generation. I also removed other grid types besides squares. There are other unused functions and variables, but as the resulting DLL is already small enough, there is no need to trim it further at the moment.

In the original code, the board is generated in the `open_square()` function. I left only the board generation calls. All the calls from that function on are mostly untouched and I treated them like a black box. In addition, the game parameters are no longer parsed from a description string, but instead they are simply passed directly to the function and via related structs.

The license [MINES_LICENSE](./MINES_LICENCE) applies to the files in the mines/ project apart from `export.h` and additional functions in `mines.c`.

## Making GameMaker extensions

Read the following sections if you are interested in developing and creating your own extensions.

## Setting up the development environment

### Windows

1. Install [GameMaker](https://gamemaker.io).
1. Install [Visual Studio Code](https://code.visualstudio.com/) or your editor of choice.
    1. Install C/C++ extensions.
        * C/C++ Extension Pack
        * CMake Language Support
1. Install [MSYS2](https://www.msys2.org/), for example following [these instructions](https://code.visualstudio.com/docs/cpp/config-mingw).
1. After installation, open the UCRT64 terminal and install the compiler toolchain.
    * You need to install GCC, CMake, and Ninja.
    ```sh
    pacman -S --needed base-devel mingw-w64-ucrt-x86_64-toolchain cmake ninja
    ```
1. Add path of ucrt64 `bin` to the Windows PATH (e.g. `C:\msys64\ucrt64\bin`).
1. Check the installation. Open the UCRT64 terminal and run:
    ```sh
    gcc --version
    g++ --version
    gdb --version
    cmake --version
    ```

#### Add UCRT64 shell as a VS Code terminal

1. Open VS Code.
1. File > Preferences > Settings and click on Open Settings (JSON) in the top right.
1. Scroll down to `terminal.integrated.profiles.windows`
1. Add a new terminal with the following parameters. Edit the path to your MSYS2 installation if required.:
    ```json
    "MSYS2 UCRT64": {
        "path": "C:\\msys64\\usr\\bin\\bash.exe",
        "args": [
            "--login",
            "-i"
        ],
        "env": {
            "MSYSTEM": "UCRT64",
            "CHERE_INVOKING": "1",
        }
    }
    ```

### Emscripten

1. Install Git if you haven't already (whether on UCRT64 or on Windows).
1. Follow the [installation instructions](https://emscripten.org/docs/getting_started/downloads.html#installation-instructions-using-the-emsdk-recommended).
    1. Clone the repository. 
    ```sh
    git clone https://github.com/emscripten-core/emsdk.git
    ```
    1. Open a UCRT64 shell in that folder and install the SDK.
    ```sh
    ./emsdk install latest
    ```

## How to configure an extension in GameMaker

1. Open GameMaker.
1. Right click on the Asset Browser > Create > Extension
1. Name the extension.
1. Set "Copies To" to your planned targets.
1. In Resources, add a file and search for the compiled DLL/.js/.wasm file(s) (see sections below).
    * The file will be copied to your project after this. You can use a script [like this one](./mines-extension/build_windows.sh) to copy it to your extension's folder every time you compile it.
1. Set each file's "Copies To" to its correct target, e.g. DLLs for Windows, .js and .wasm for GX.games.
1. Double click on the file.
1. In Functions, add a function (do this for DLL files and JS files).
    1. Name the function.
        * Name: Name of the function as it will be called from GameMaker scripts. Must be unique.
        * External Name: Name of the function in your DLL or JS file.
    1. Set the return type. If it's a void function (no return value), set it to `Double`.
    1. Add the arguments and their types.
        * If you want to accept a buffer (`char *, int *`), set it as a string type (also see [restrictions](#restrictions); it may work with double but I haven't tested it).
    1. Write the JSDoc documentation (see [mines.h](./mines-extension/mines/include/mines.h)).
    1. Write the help text, which is a string with hints/help for the function arguments, separated by commas.
1. If you don't see the function or it doesn't show the documentation, restart GameMaker.
1. Call extension functions from your scripts.

### Restrictions

GameMaker's extension editor only allows configuring double or string type arguments. Extension functions can accept pointers to buffers if they are configured as "string" parameters. In addition, in DLL extension functions with more than four arguments, all arguments must have the same type. For example, in such a function, it would not be possible to pass string and double values; you have to split that into different functions or change your extension's logic (also see [note below](#note)).

You can work with more complex data if you implement the [YYRunner Extension Interface](https://github.com/YoYoGames/GMEXT-Steamworks/blob/194a778f07a0271dcdde64e220bd4596f81c8f81/source/Steamworks_vs/Steamworks/Extension_Interface.h). See [this discussion on Reddit](https://www.reddit.com/r/gamemaker/s/mmSkyPbe7A) by BonnieDTF and official extensions like [GameMaker's Bluetooth Extension](https://github.com/YoYoGames/GMEXT-Bluetooth/tree/main).

Note that using that in a Wasm extension may be more difficult because [your module will not be able to directly use the memory in the pointers passed to the interface](#buffer-access). I believe it will need additional JS glue code.

#### Note

After writing the extension, I realized it might be possible to pass a buffer address as a double and cast it using `uintptr_t`, but I haven't tested it yet.

```c
var buffer = buffer_create(buffer_size * buffer_u8, buffer_fixed, 1);

// Call extension function
my_function(buffer_get_address(buffer), buffer_size);
```

```c
#include <stdint.h>

// Untested
void my_function(const double address, const double size)
{
    unsigned char *buffer = (unsigned char *)(uintptr_t)address;
    
    // Use buffer
}
```

## GameMaker DLL extension

DLL extensions can be written in C/C++, but the function declarations must be C-compatible.

On Windows, for example, you can create an `extension.c` file with the following contents:
```c
__declspec(dllexport) double extension_add_numbers(const double first, const double second)
{
    return first + second;
}

__declspec(dllexport) void extension_clear_buffer(unsigned char* buffer, const double buffer_size)
{
    // If you want an int value, you have to cast all double arguments
    for (size_t i = 0; i < (size_t)buffer_size; i++)
    {
        // This is just an example, you could do this with memset, or simply GameMaker's built-in functions
        buffer[i] = 0;
    }
}
```

Compile that file as a library to obtain a DLL file (use the [CMake project](./mines-extension/CMakeLists.txt) as a template).

The first extension function would have a `double` return type and would accept two `double` arguments.

The second extension function would have a `double` return type, and would accept a `string` argument and a `double` argument. To pass a buffer to this function, you'd need to create a type `buffer_u8` buffer with `buffer_create()` and pass its address with `buffer_get_address()`. The type is `buffer_u8` because the argument is an `unsigned char *`.
```c
// GameMaker code
// Function 1
var result = extension_add_numbers(1, 2);

// Function 2
var buffer_size = 32;
var buffer = buffer_create(buffer_size * buffer_u8, buffer_fixed, 1);

// Call your function
extension_clear_buffer(buffer_get_address(buffer), buffer_size);

// Do stuff with the buffer ...

// Delete the buffer
buffer_delete(buffer);
buffer = -1;
```

## GameMaker Web extension

This extension is for the GX.games target. It imports a WebAssembly module that you can invoke with some additional Javascript code.

You can use the same C codebase as for the DLL extension, but you must compile it to Wasm. In addition, you have to declare functions with `EMSCRIPTEN_KEEPALIVE` instead of `__declspec(dllexport)` (which is Windows only). To handle both scenarios you can use a platform-dependent `#define`; look at [export.h](./mines-extension/mines/include/export.h).

To compile to Wasm, you need to [install the Emscripten SDK](#emscripten) and [configure your CMake project](https://emscripten.org/docs/compiling/CMake.html#cmake-support) to build a Wasm target.

To avoid issues with GameMaker's own Wasm runner, make sure to compile your modules with the `-sMODULARIZE=1` flag, otherwise the game might not load at all.

You can also consider using the [recommended flags](https://emscripten.org/docs/compiling/best_practices.html#recommended-flags). However, you should not use the option `-sEXPORT_ES6` as you may get the error "import.meta may only appear in a module".

Compile the project to obtain a .wasm file and a .js file. In GameMaker, add both of these files to the extension. In addition to these two files, you need to create an additional JS file that will provide the glue code between the Wasm module and your scripts. See [extern-post.js](./mines-extension/mines/js/extern-post.js). In this file you will write the extension functions that you will set up and call in GameMaker.

You can link this file with the `<module>.js` file using the `--extern-post-js` option and setting the CMake property `LINK_DEPENDS`. This way, if you edit the file, CMake will update the output `<module>.js` file. You need to use the "extern-post" option because this code needs the module to be defined first. Lastly, you can also consider minifying this file before building the module.

**Note:** If you don't use the `--extern-post-js` option, in GameMaker, add your file after the compiled/generated .wasm and .js, because this file needs the module to be defined first.

In this glue file, the most important part is to override the `locateFile` function. GameMaker will place your .wasm file in an `assets/` folder, but by default your `<module>.js` file will try to look for it in the root folder. Override this function to tell it to search for the file in the assets folder instead.

To use your Wasm module, you must first initialize it:
```js
// We store the instance so that we can use it in other functions in this file
let moduleInstance = null;

// This is the name you pass to the `-sEXPORT_NAME=` flag
moduleName({
    // Override this function to get the .wasm file from the assets folder
    locateFile: (path, prefix) => prefix + "assets/" + path
}).then(
    instance => {
        moduleInstance = instance;
    },
    error => {
        moduleInstance = null;

        console.error("Failed to initialize Wasm module: ", error);
    }
)
```

The generated `<module>.js` file will automatically download the `<module>.wasm` file when the game starts.

You may also want to expose a function so that your scripts can check if the module is ready. Also consider setting additional variables to get or notify the error if it fails to load:
```js
function moduleIsReady() {
    return wasmInstance != null;
}
```

Lastly, implement your extension functions and use them to call functions from your Wasm module:
```js
function extensionAddNumbers(first, second) {
    // In the module, your C functions will have a leading underscore
    return wasmInstance._extension_add_numbers(first, second);
}

function extensionClearBuffer(buffer, bufferSize) {
    // If the first argument is string type, GameMaker passes the address as a string like "0x1234..."
    // Convert it to an int before using it
    const bufferAddress = parseInt(buffer, 16);

    // Allocate a buffer in your module's memory and pass it

    // ...
}
```

To call your extension functions, simply use the name configured in the extension editor. If you configured a different name, check `os_type` beforehand to make sure you call the correct function:
```c
if (os_type == os_gxgames)
{
    // Web target
    web_extension_add_numbers(1, 2);
}
else
{
    // Desktop / other targets
    extension_add_numbers(1, 2);
}
```

#### Buffer access

Because each Wasm module has separate memory, your module will not be able to access data stored in a buffer address passed from GameMaker. To handle this you need to allocate memory in your module, copy the data, and pass this pointer instead. See for example [this blog post](https://dev.to/iprosk/playing-with-low-level-memory-in-webassembly-257i) and [msys-mines.js](./mines-extension/mines/js/msys-mines.js).

#### Proxies

If you use a [proxy file](https://manual.gamemaker.io/lts/en/index.htm#t=The_Asset_Editors%2FExtension_Creation%2FCreating_An_Extension.htm), you might be able to use the same function names and documentation as in the DLL extension, but I couldn't get it to work. I always got an error like "Error occured: RuntimeError: index out of bounds" when making a JS proxy for a DLL file, even in a simple example.

# Building the extensions

## Windows debug

```sh
cmake --preset windows-debug
cmake --build --preset windows-debug
```

## Windows release

```sh
cmake --preset windows-release
cmake --build --preset windows-release
```

## Wasm

```sh
# Path to your EMSDK
export EMSDK=/c/emsdk/ 

cmake --preset wasm-release
cmake --build --preset wasm-release
```

# Useful links

* [Simon Tatham's Portable Puzzle Collection](https://www.chiark.greenend.org.uk/~sgtatham/puzzles/)
* [GameMaker - The Extension Editor](https://manual.gamemaker.io/lts/en/index.htm#t=The_Asset_Editors%2FExtensions.htm)
* [GameMaker - Introduction to Creating Extensions in GameMaker](https://gamemaker.io/es/help/articles/introduction-to-creating-extensions-in-gamemaker)
* [GameMaker - JSDoc Comments](https://manual.gamemaker.io/lts/en/The_Asset_Editors/Code_Editor_Properties/JSDoc_Script_Comments.htm)
* [GameMaker - YYRunner Extension Interface header file](https://github.com/YoYoGames/GMEXT-Steamworks/blob/194a778f07a0271dcdde64e220bd4596f81c8f81/source/Steamworks_vs/Steamworks/Extension_Interface.h)
* [MDN Web Docs - Compiling a new C/C++ module to WebAssembly](https://developer.mozilla.org/en-US/docs/WebAssembly/Guides/C_to_Wasm)
* [Emscripten - CMake support](https://emscripten.org/docs/compiling/CMake.html#cmake-support)
* [Emscripten with CMake](https://stunlock.gg/posts/emscripten_with_cmake)
* [Igor Proskurin - Playing with low-level memory allocation in WebAssembly](https://dev.to/iprosk/playing-with-low-level-memory-in-webassembly-257i)
* [DragoniteSpam - DLLs, Buffers, and Pointers - GameMaker Tutorial](https://www.youtube.com/watch?v=AzbhaAvTvfQ)
* [YellowAfterlife - Rust x GameMaker example](https://github.com/YAL-GameMaker/GMSDLL.rs)