# gpu2 in Claude

`gpu2 --mcp` lets Claude look at the world, measure it and build it, on your own computer. No window opens: the pictures are rendered apart, on the real GPU.

## Install it (Claude Desktop)

You need [Claude Desktop](https://claude.com/download) and a gpu2 that you have built (`Make.bat` or `make`). A chat in a web browser cannot start programs on your computer.

1. In Claude Desktop open **Settings > Desktop app > Extensions** (in Spanish: **Ajustes > Aplicación de escritorio > Extensiones**; in older versions: **Settings > Extensions**).
2. Drag `gpu2.mcpb`, from this repository's root, into that window. If dragging does nothing: **Advanced settings > Install Extension...** and choose the file.
3. Press **Install**. It asks for **The gpu2 program**: choose the `gpu2.exe` (macOS: `gpu2`) that you built. Leave it in its folder: it needs `assets/`, `src/` and `tools/` beside it.
4. Check that the extension is switched on, and begin a new chat.

Then ask, for instance:

- "Show me the beach at sunset in a storm."
- "What am I looking at in my gpu2 window?"
- "How many ms does the forest take, and how many without its plants?"
- "Build gpu2 and tell me what the compiler says."

`gpu2.mcpb` holds no program, only the way to yours. After a build there is nothing to install again.

## What Claude can do with it

| tool | what |
|---|---|
| `see` | a picture from a place or a camera, at a day, an hour, in a weather |
| `live` | what you see in your own window now: it looks, it does not steer |
| `measure` | how long the GPU takes for a view, with and without a part of it |
| `run` | lines of the ticket language (`src/serve.c`) |
| `job` | asks for something that took longer than 45 s, or takes it back |
| `build` | builds from the sources and starts the renderer again |
| `places`, `state`, `help` | the named places; is the renderer there; the ticket language |

Every call becomes a ticket in `out/`. The first call starts the renderer (`gpu2 --serve --headless`, no window and no console); it is built and started again when `build` is called, leaves after twenty minutes without a call, and goes when Claude does. `tools\host.bat` is not needed. Who works without Claude can still keep it open; then that one serves.

## If something is wrong

- **The extension does not start:** the path is wrong, or gpu2 is not built. Its settings are in the same Extensions window. On a command line `gpu2 --mcp` must stay there and wait without a word (Ctrl+C ends it).
- **The first picture takes long:** the server may be building or making the land (half a minute and more). Claude asks for it again with `job`.
- **"no window of gpu2 is open":** `live` needs one that you have opened yourself. `see` does not.
- **Two of everything:** gpu2 is also in `claude_desktop_config.json`. Keep one of the two.
- **Remove it:** in the same Extensions window.

## Without the extension

**Settings > Developer > Edit config**, then start Claude again:

```json
{ "mcpServers": { "gpu2": { "command": "C:\\prj\\gpu2\\gpu2.exe", "args": ["--mcp"] } } }
```

Any other MCP client that starts programs takes the same command and argument.

## Changing the extension

Its files are in `tools/mcpb/`; `python3 tools/mcpb.py` packs them into `gpu2.mcpb`. Raise `version` in `manifest.json` when you do.
