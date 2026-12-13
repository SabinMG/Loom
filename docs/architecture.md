# Loom architecture

Loom is an immediate-mode C++20 UI library. Application code describes the UI every frame. The library turns that into triangles any renderer can draw. It owns no window, no GPU resources and no event loop: a **host** supplies input and draws the output.

```
 host (examples/sdl3_host)                 Loom (include/loom, src)
 ┌──────────────────────────┐   Input      ┌──────────────────────────────────────┐
 │ window + events ─────────┼────────────► │ Context   frame, IDs, hover, focus,  │
 │                          │              │           windows, layout, popups    │
 │                          │              │   ▲ Widgets.hpp: free functions on    │
 │                          │  DrawData    │   │ Context's public API              │
 │ renderer adapter ◄───────┼───────────── │ DrawList  triangles + scissor cmds    │
 │ (SDL_Renderer here)      │ FrameOutput  │ FontAtlas stb_truetype → RGBA8 atlas  │
 │ cursor / IME ◄───────────┼───────────── │                                      │
 └──────────────────────────┘              └──────────────────────────────────────┘
```

## 1. Library layout

| Path | Contents |
|---|---|
| `include/loom/Math.hpp` | `Vec2`, `Rect`, `Color` |
| `include/loom/Input.hpp` | platform-neutral `Input` (mouse, keys, text, mods) and `FrameOutput` (cursor, wantMouse/Keyboard/TextInput, IME rect) |
| `include/loom/DrawList.hpp` | `Vertex`, `DrawCmd`, `DrawList` (shapes, text, images), `DrawData` |
| `include/loom/Font.hpp` | `FontAtlas`, `Font` |
| `include/loom/Style.hpp` | colours and metrics; `lightStyle()` |
| `include/loom/Context.hpp` | the core: frames, IDs, windows, layout, interaction, retained state, popups, tooltips |
| `include/loom/Widgets.hpp` | umbrella for the standard widgets in `include/loom/widgets/` (one header per category: Text, Buttons, Values, InputText, Choices, Structure, Media, Menus, AppLayout) |
| `include/loom/Scopes.hpp` | RAII scope objects (`loom::scoped::Window`, `TreeNode`, `Disabled`, ...) |
| `include/loom/loom.hpp` | umbrella header |
| `src/Context.cpp` | frame flow, IDs, layout, hit-testing, state store, scope stack and error reporting, disabled state, item state |
| `src/Windows.cpp` | windows, scroll regions, popups, tooltips (the containers) |
| `src/widgets/*.cpp` | the standard widgets, one file per header, written only against the public API; `WidgetsInternal.hpp` holds their shared helpers |
| `src/DrawList.cpp` | tessellation (AA fringes), text, command generation |
| `src/Font.cpp` | glyph rasterisation and atlas packing |
| `src/Memory.hpp` | `FrameArena`, the per-frame bump allocator |
| `third_party/stb/stb_truetype.h` | vendored, compiled privately (public domain / MIT) |
| `examples/common/` | shared by the three renderer hosts: the demo UI (`Demo`) and SDL3 event translation (`Sdl3Platform`) |
| `examples/sdl3_host/` | the demo on SDL_Renderer (adapter in `Sdl3Renderer`) |
| `backends/opengl/` | `Loom::opengl` (optional, no dependencies): `Renderer` plus `GlFunctions.hpp`, the GL subset it loads at runtime |
| `backends/vulkan/` | `Loom::vulkan` (optional): `Renderer` (pipeline, per-frame buffers, atlas upload, texture registry), GLSL in `shaders/` with embedded SPIR-V `*.inl`, `tools/compile_shaders.sh` |
| `examples/opengl_host/` | the demo on `Loom::opengl`: SDL3 GL context (3.3 core or ES 3.0 with `--gles`) |
| `examples/vulkan_host/` | the demo on `Loom::vulkan`: vk-bootstrap device/swapchain setup (`VulkanContext`) |
| `examples/editor/`, `examples/gallery/` | standalone showcase apps (their own SDL3 host code) |

## 2. Ownership model

| Object | Owner | Lifetime / validity |
|---|---|---|
| `FontAtlas` | host | must outlive every `Context` that uses it |
| `Font` | its `FontAtlas` | as long as the atlas; `Font*` never dangles before that |
| `Context` | host | one per UI (one per OS window, typically) |
| windows, their `DrawList`s, popups | `Context` | for the context's lifetime; buffers keep their capacity |
| widget state (`Context::state<T>`) | `Context` | freed about 600 frames after its last use |
| `DrawData` returned by `endFrame()` | `Context` | until the next `beginFrame()` |
| `std::string_view` from `Context::format()` | `Context` frame arena | until the next `beginFrame()` |
| bound values (`bool&`, `float&`, `std::string&`) | application | widgets read and write them during the call only |
| GPU textures | host | the library only sees `TextureId` numbers |

The toolkit never stores pointers to application data between frames. State the application owns, such as values and selections, stays in the application. The toolkit only remembers interaction state: positions, scroll offsets, open/closed flags, the text being edited, and the hot, active and focused widgets.

## 3. Frame flow

```
host:  collect events into loom::Input
       ctx.beginFrame(input, framebufferSize)
           – decide the hovered window from LAST frame's window rects (top layer first)
           – a press outside popups closes them; a press on a window raises it
       application code: beginWindow → widgets → endWindow, popups, tooltips
           – each widget: allocate() a rect → interact() → draw into the window's DrawList
       const DrawData& d = ctx.endFrame()
           – close popups nobody drew, finish lists (normalise atlas uvs, drop empty cmds)
           – order: normal windows back→front, popups bottom→top, tooltip
           – release lost mouse capture / focus, sweep old widget state
       input.clearFrameEvents()
       host renderer draws d; host applies ctx.output() (cursor, IME)
```

### IDs
An `Id` is a 64-bit FNV-1a hash of a label, seeded with the top of the ID stack. Windows push their own ID, so the same label in two windows never collides. Use `pushId(index)` inside loops. Text after `##` is hashed but not shown: `"Delete##3"`, `"##search"`.

### Interaction rules
- **Hot** is the widget under the mouse. **Active** is the widget that got the press: it captures the mouse until the button is released. **Focus** is the widget that gets keyboard input (text fields). **Nav** is the item with the keyboard focus ring (see below).
- A widget is hovered only if its window is the hovered window, the point is inside both its rect and the current clip rect, and no other widget is active.
- Presses are read from the frame's event list, and releases from the current button state. A press and release that both happen inside one frame still produce a click.
- The first widget to take a press becomes active. Window chrome (collapse, close, title drag, resize grip) is handled before the content, so it wins over content that overlaps it.
- `FrameOutput::wantMouse` and `wantKeyboard` tell the host when to keep input away from the application (camera controls, shortcuts). `wantMouse` is also true while a modal is open, and `wantKeyboard` while the focus ring is shown.
- `takeMouseWheel(rect)` lets a widget claim the wheel before its window does (the multi-line editor uses it). Content is laid out before the window applies the wheel, so the innermost taker wins.

### Layout
A layout frame is a column with a cursor. `allocate(size)` returns the next rect: full width by default, `frameHeight()` tall by default. `beginRow({weights})` splits the width. A weight above 0 takes a share of the free space, and a weight below 0 is a fixed number of logical pixels. Extra items wrap onto new lines, so a row also works as a grid. Labelled widgets split their rect into a label column (`Style::labelRatio`) and a control.

Windows and scroll regions each push a layout frame. Content height is measured during the frame and used on the next one for scroll ranges, scrollbars and auto-size. That is one frame of latency, and it is invisible in practice.

### Scopes and misuse reporting
Every container pushes an entry (kind and name) onto a scope stack when it opens, and its `end*()` pops it. An `end*()` that does not match the innermost entry is reported and ignored, so the stack stays consistent. At `endFrame()` any entries still open are reported one by one, and the layout, window and ID stacks are unwound so the frame still renders. Reports go through `setErrorHandler()`; the default prints to stderr and aborts when `NDEBUG` is not defined. Custom containers use `pushScope(ScopeKind::Custom, name)` and `popScope()`.

### Styles and themes
`Style` is a plain struct of colours and metrics, read by widgets when they draw. The themes are functions that return one (`darkStyle()`, `lightStyle()`, `highContrastStyle()`), and `withAccent()` derives the accent family from one colour: hover and pressed shades, the selection tint, the active title bar, and `onAccent` (black or white, chosen by the accent's luminance). The tests check theme contrast against WCAG: body text at least 7:1 and dim text at least 4.5:1 against window, popup and header backgrounds. `Style::frameBorderWidth` outlines framed controls; only the high-contrast theme sets it.

`pushStyle()` copies the whole style onto a stack and opens a `Style` scope, and `popStyle()` restores the copy. Copying the whole style (under 200 bytes) keeps pushes of any number of fields correct, at a cost that does not matter at UI rates. A push left open is reported like any other scope, and `endFrame()` restores the style from the bottom of the stack.

### Fonts and merging
A `Font` is one face at one pixel size, with glyphs rasterised into the shared atlas on first use. `mergeFontFromFile()` appends more faces to a font: when the primary face has no glyph for a code point, merged faces whose range contains it are tried in order, and the first match is rasterised at its own scale (`sizeScale`) and offset into the same atlas. Line metrics come from the primary face only, so merged icons never change line height. Code points nobody has fall back to U+FFFD, then `?`.

### Docking
A dock space (`dockSpace()`) owns a tree of `DockNode`s: splits with a direction and ratio, and leaves holding windows in tab order. Its id is also the root node's id, and child ids are derived from their parent's, so a layout saved as text (`saveDockLayout()`, one line per node and per window) loads back with the same ids. Windows are keyed by their title hash, as `beginWindow()` keys them.

Each dock space has a background host window at the back of the draw order. `dockSpace()` lays out the tree using the windows that were visible last frame (a node whose windows were not submitted gives its space to its sibling, and gets it back when they return), handles splitter drags, and applies a drop released this frame. A docked window's `beginWindow()` takes its leaf's content rectangle, is placed just above the host in the draw order, and never comes to the front. Tab bars are drawn at `endFrame()`, so tabs show this frame's titles. Tab clicks, reordering, close buttons and dragging a tab out are handled there too, and take effect next frame. Dragging a tab out removes the window from its node (an emptied node collapses into its sibling) and turns the drag into a title-bar drag of the now-floating window, so it can be dropped back in one gesture.

While a floating window is dragged by its title, the drop targets of the node under the mouse (centre plus four sides) and of the dock space edges are drawn in an overlay list above everything. The target under the mouse is remembered, and the release docks the window there.

### Disabled state
`beginDisabled()` keeps a counter. While it is non-zero, `interact()` returns an empty `Interaction`, so nothing is hovered, pressed or made active, and every widget is disabled without code of its own. Fading is done in the draw list: `DrawList::setAlphaScale()` marks where a disabled range starts, and the alpha of the vertices in that range is scaled when the range ends. Widgets draw with their normal colours. `ButtonOptions::enabled` and `menuItem(..., enabled)` open the same scope.

### Item state
The context remembers the active and focused IDs as they were at `beginFrame()`, and the item that became active during the frame. Comparing them with the current values against the last item gives `isItemActivated()` and `isItemDeactivated()`; a click that presses and releases within one frame reports both. Widgets call `markItemEdited(id)` when they change their value. The edit flag lasts for the activation ("edit session"), which is what `isItemDeactivatedAfterEdit()` reports. Text fields count as active while focused, so a text edit ends when the field loses focus (Enter, Escape or a click elsewhere).

### Keyboard navigation
Every `interact()` call is a navigation stop unless it passes `InteractNoNav` (window chrome, scrollbars, splitters, table grips). While a Tab, Shift+Tab, Down or Up request is pending, items register in submission order, and the context remembers the first, the last, and the ones just before and after the current nav item. At `endFrame()` the ring moves to the next one, wrapping at the ends; the move is visible one frame later. Only the items of one window take part: the front normal window, or the top popup while one is open. When that popup closes, the ring returns to the item it was opened from.

The item with the ring learns about it through `Interaction`: `navFocused` (the context also draws the ring around its rect), `navEntered` once when the ring arrives (text fields start editing; the item is scrolled into view), `navActivated` with `clicked` for Space or Enter, and `navStep` for Left/Right (sliders, drags). Keys go to a text field while it is being edited, except Tab, which leaves it. A mouse press hides the ring and moves it, hidden, to the pressed item.

### Popups and tooltips
Popups form a stack, so a popup opened from inside a popup keeps its parent open. A popup that was not shown last frame is laid out once invisibly to measure its size, so it never flashes at the wrong size. `wasPopupClosedByThisPress()` lets an opener (combo, colour button) close its popup on click instead of reopening it.

A **modal** is a popup entry flagged `modal`. It is centred, draws a full-screen dim (`Style::modalDim`) at the start of its own draw list (popups draw after all normal windows, so the dim covers them), and changes three rules: hover is searched only in the modal and the popups above it, a press outside never closes it, and Escape closes it only if `closeOnEscape` is set. Text focus is dropped when it opens.

Tooltips and the **drag-and-drop preview** share one implementation (`beginOverlay`): an auto-sized box at the mouse, on the top layer, that never takes the mouse.

### Drag and drop
`beginDragSource()` turns the active item into a drag source once the mouse has moved 4 logical pixels from the press. The payload (type string and bytes) is copied into the context. Drop targets cannot use normal hovering, because the source holds the mouse, so `beginDropTarget()` hit-tests the last item's rect with `isMouseOver()`. `acceptDragPayload(type)` highlights a matching target and returns the payload on the frame the button is released. The drag ends at `endFrame()` when the button is up (every target has seen the release by then), or when the source stops calling `beginDragSource()`. Escape cancels it, and the same press cannot start it again.

### Tables and the list clipper
Tables are written against public layout calls only. Each cell narrows the layout column with `pushColumn(x0, x1)` and moves the cursor to the row top with `setCursorY()`, so any widget (and any number of widgets) works in a cell. A row's height is known only after its cells, so the row background is a `DrawList::deferredRect()`: a quad reserved when the row starts and filled in (rect, stripe or hover colour) when it ends. Column widths are stored as fractions of the table width, so tables follow window resizes; dragging a border moves width between the two neighbouring columns. A table with a height wraps its body in a scroll region under the header and keeps the scrollbar gutter free, so header and body columns line up.

`ListClipper` measures the first item (or takes a given pitch), computes the visible range from `visibleRegion()`, and skips the rest with `setCursorY()`, so the scroll range still covers every item. Inside a table it closes the open row before measuring and keeps the row counter equal to the data index, so stripes and ids stay stable while scrolling.

## 4. Rendering contract

What a host renderer must do:
- One vertex format: `pos (float2, pixels) · uv (float2) · color (RGBA8, straight alpha)`, 20 bytes. Output = `vertex colour × texture(uv)`.
- Blending: `src·srcAlpha + dst·(1 − srcAlpha)` for colour.
- For each `DrawList` in `DrawData::lists`, and each `DrawCmd` in it: set the scissor to `cmd.clip`, bind `cmd.texture`, then draw `cmd.indexCount` 32-bit indices starting at `cmd.indexOffset`.
- `TextureId 0` is the font atlas. Upload `FontAtlas::pixels()` (RGBA8, bytes R,G,B,A) whenever `FontAtlas::version()` changes; the size can change too. Any other id is an application texture the host knows how to bind.

No custom shader is needed. This is why the SDL_Renderer adapter is about 100 lines, and why OpenGL, Vulkan, D3D or Metal backends are equally small. Shapes and text share the atlas: a white block in its corner serves solid fills. A typical frame is a handful of draw calls, one per clip change per window.

## 5. Memory

- **Retained buffers.** Each window keeps its `DrawList`, whose vectors are cleared each frame, not freed. Steady-state frames do no allocation for geometry.
- **Frame arena** (`src/Memory.hpp`). Formatted strings and password masks are bump-allocated from 64 KiB blocks that are reset, not freed, every frame. Requests larger than a block get a block of their own, which is released at the next reset.
- **State store.** `state<T>(id)` holds type-checked slots in a hash map. A slot is swept when it has not been touched for 600 frames, so state for widgets that disappear does not pile up. References stay valid until `endFrame()`.
- **Font atlas.** Glyphs are rasterised the first time they are used and packed into shelves. The atlas grows only in height, up to 4096. Vertices store atlas uvs in texels, which are normalised in `DrawList::finish()`, so a glyph added mid-frame never invalidates geometry already emitted. If the atlas fills completely, it is cleared and glyphs are rasterised again; that frame may show stale text.

## 6. Writing a widget

Every standard widget follows this pattern, using only public API. A custom widget is no different:

```cpp
bool colorDot(loom::Context& ctx, std::string_view label, bool& on) {
    const loom::Rect r = ctx.allocate({ctx.frameHeight(), 0});   // 1. reserve space
    const loom::Id id = ctx.makeId(label);
    const loom::Interaction in = ctx.interact(id, r);            // 2. hit-test
    ctx.setLastItem(id, r, in.hovered);                        //    (tooltips, context menus)
    if (in.clicked) {
        on = !on;
        ctx.markItemEdited(id);                                //    (isItemEdited, undo)
    }
    ctx.drawList().circleFilled(r.center(), r.height() * 0.4f, // 3. draw
                                on ? ctx.style().accent : ctx.style().button);
    return in.clicked;
}
```

Use `ctx.state<T>(id)` for anything the widget must remember between frames, such as drag start positions or animation progress. The widget needs no code for disabled scopes: `interact()` already returns nothing there, and the draw list fades what it draws.

## 7. Trade-offs

| Decision | Why | Cost |
|---|---|---|
| Immediate-mode API, retained interaction state | A UI is a function of application state, so there is no widget tree to keep in sync. | The UI code runs every frame (cheap: about 6k vertices for the full gallery). |
| Hover from the previous frame's **window** rects, but the current frame's **widget** rects | Overlapping windows and popups block what is beneath them, and moving layouts have no lag. | A window that moves under a still mouse updates its hover one frame late. |
| CPU-built anti-aliasing fringes, plain vertex format | Any renderer can draw it, with no custom shader. | More vertices than SDF shapes. RenderEngine's editor toolkit uses SDF boxes, which need its own shader. |
| stb_truetype, vendored | One header, no build dependency, offline builds. | No hinting and no shaping (no HarfBuzz): left-to-right scripts only for now. |
| Widgets are free functions on public API | They prove the extension API, and they can be swapped or forked without touching the core. | Shared widget plumbing such as tab bars or "last input" lives in a scratch state entry. |
| Static library | No export macros yet, so it stays simple on every platform. | Building as a shared library needs `LOOM_API` export macros first. |
| Single-threaded per `Context` | Matches how UI is built. | Use one context per thread if needed; fonts are not thread-safe. |

## 8. Relation to RenderEngine's editor toolkit

RenderEngine's editor toolkit (a separate, private library that is also called loom) is Blender-style, and this library borrows its proven ideas: hashed ID stack, region hover from the previous frame, retained state table, measuring pass for popups, host backends. Loom differs where general-purpose reuse matters:
- the plain vertex format, rather than SDF vertices
- stb_truetype rather than FreeType
- floating windows rather than a tiled area tree
- widgets as free functions

## 9. Next steps
- Done in Phase 2: keyboard navigation, multi-line text, tables, ListClipper, modals, vector fields, drag and drop.
- Phase 4, in progress: docking is done; text shaping and accessibility are next.
- Done in Phase 3: style stack and themes (dark, light, high contrast, `withAccent`), font merging for icon fonts, golden-image tests with a CPU rasterizer, a sanitizer option and CI job, Windows and macOS CI, and a Doxygen target.
- Shader-drawn shapes (as Knit did on 2026-12-12): rounded rects, borders and circles become one quad each, with the fragment shader computing the rounded box's signed distance (per-corner radii, optional outline) as anti-aliased coverage, as WebRender does. In Knit this cut vertex counts by 35–65% with pixel-identical screenshots. Work: grow `Vertex` with shape position, half-size, four radii and border (20 → 56 bytes; half-size 0 = not a shape; output = colour × texture × coverage, so rounded images come free), add `DrawList::roundedRect`, update the OpenGL and Vulkan shaders and regenerate the SPIR-V, then update §4. Two Loom-specific parts: the SDL_Renderer adapter can't run custom shaders, so either keep a CPU-fringe fallback for it (an option on `DrawList`) or drop that host; and the golden tests' CPU rasterizer has to evaluate the same distance function, after which the golden images are regenerated and checked by eye.
- Submenus. The popup stack already supports nesting.
- Text shaping (HarfBuzz) behind an option, and an embedded default font.
- More backends: Direct3D 11/12 (see below). Vulkan and OpenGL are done.
- `LOOM_API` export macros for shared-library builds.
- A retained-mode sibling, Knit, lives in its own repository (CSS styles, `.kui` markup, data binding). The two share no code: each carries its own math, font and draw-list layer.

### Planned: file dialogs (`Loom::dialogs`)
A separate, optional library in `extras/dialogs/` (CMake option `LOOM_BUILD_DIALOGS`, target `Loom::dialogs`). It links `Loom::loom` and `std::filesystem`, and uses only the public `Context`/`Widgets` API. The core keeps its rule of no OS or filesystem access.

- **One themed `loom::FileDialog`** with three modes: Open (optionally multi-select), Save, and Folder.
  ```cpp
  loom::FileDialog dlg({.mode = loom::FileDialog::Mode::Open,
                      .filters = {{"Images", {".png", ".jpg"}}, {"All files", {}}},
                      .startPath = home});
  if (loom::button(ctx, "Open...")) dlg.open();
  if (auto result = dlg.draw(ctx)) loadImage(result->front()); // a value once, on OK
  ```
- **Contents:**
  - a path bar with clickable segments, plus Back/Up
  - a sidebar with Home, Desktop, Documents and drives or mounts
  - a sortable list (name, size, date) with folders first
  - a filename field and a filter combo box
  - an overwrite confirmation on Save, and a show-hidden toggle
- **Behaviour:**
  - Folders are read when entered, not every frame.
  - Errors such as "permission denied" are shown inline.
  - The dialog handles Windows drive letters, symlinks and slow network folders.
- **Core pieces it needs:** modal dialogs, tables and `ListClipper`, all available since Phase 2.
- **Native alternative:** SDL3's `SDL_ShowOpenFileDialog`, `SDL_ShowSaveFileDialog` and `SDL_ShowOpenFolderDialog` belong in the host, not in a UI library. `examples/sdl3_host` will show both versions side by side.

### Planned: renderer backends (`backends/`)
Optional libraries that draw `loom::DrawData` with a specific graphics API. Each one is off by default, and the core never links a graphics API. A backend never creates the device or swapchain: the app passes in what it already has, and the backend records draw commands into the app's frame. Each API gets a standalone sample app (`examples/<api>_host`).

| Backend | Target | Platforms | Notes |
|---|---|---|---|
| Vulkan 1.3 | `Loom::vulkan` | Linux, Windows, Android, macOS (MoltenVK) | **done**: dynamic rendering, embedded SPIR-V, optional volk; sample `examples/vulkan_host` |
| OpenGL 3.3 core / GLES 3 | `Loom::opengl` | everywhere | **done**: no dependencies, the app supplies the GL loader; sample `examples/opengl_host` |
| Direct3D 11 | `Loom::d3d11` | Windows | about 250 lines; HLSL compiled to embedded bytecode |
| Direct3D 12 | `Loom::d3d12` | Windows | as explicit as Vulkan: the app owns the device, command list and descriptor heaps |
| Metal (maybe) | `Loom::metal` | macOS, iOS | only if native Apple support is wanted (Vulkan via MoltenVK already covers macOS) |

They all follow the same contract (§4): one pipeline, straight alpha blending, a scissor and texture per `DrawCmd`, an atlas re-uploaded when `FontAtlas::version()` changes, and app textures registered for a `TextureId`. Direct3D backends need a Windows machine or Windows CI to build and test.

### Vulkan backend details
- **Two calls per frame.** `prepare()` runs outside the rendering pass, because copies and barriers are not allowed inside one. It writes this frame slot's vertex and index buffers and records the atlas upload. `render()` runs inside the app's `vkCmdBeginRendering` and binds the pipeline, push constants (pixel → clip scale/translate), buffers, and then the scissor and descriptor set for each `DrawCmd`.
- **Memory.** Per frame slot: host-visible, coherent vertex and index buffers that grow to the next power of two and never shrink. Images are device-local. Raw `vkAllocateMemory` is used: only a handful of allocations ever happen, so no VMA dependency.
- **Synchronisation.** The app waits on the frame slot's fence before `prepare()`, so that slot's buffers are free to overwrite. The atlas image is shared across frames. A re-upload into the same image waits on earlier fragment reads with a barrier. When the atlas grows, a new image is made and the old one is retired.
- **Deferred destruction.** Retired atlases and `destroyTexture()` go to a graveyard. Entries are freed after `framesInFlight` more `prepare()` calls, when no frame in flight can still reference them.
- **Textures.** One combined image sampler descriptor set per texture, from a single pool (1024 sets). `registerTexture()` borrows the app's view. `createTexture()` owns its image and uploads synchronously on `InitInfo::queue`.
- **Colour space.** The pipeline has a specialisation constant: with an `*_SRGB` target the fragment shader converts sRGB → linear before writing, so the output matches the UNORM and SDL backends.
- **Verified:** Khronos validation with zero errors on llvmpipe, including repeated swapchain resizes. On a real GPU, check on-screen (headless surfaces only run on llvmpipe here).

### OpenGL backend details
- **No dependencies.** `GlFunctions.hpp` declares the ~45 functions and 56 constants it uses (the constants are checked against Khronos `glcorearb.h`). They're loaded at construction through `InitInfo::loader`. A missing function throws, with its name in the message.
- **One code path for GL 3.3 core and ES 3.0.** `GL_VERSION` decides the shader header (`#version 330 core` or `#version 300 es` with `highp`, so uvs stay exact on large atlases). Each list is uploaded on its own with list-relative indices, so `glDrawElementsBaseVertex` (not in ES 3.0) isn't needed.
- **Buffers.** One VAO, one vertex buffer and one index buffer, re-specified per list with `GL_STREAM_DRAW` (orphaning). This is simple, and drivers handle it well at UI sizes.
- **State.** `render()` saves and restores what it changes, so it can be dropped into an existing GL renderer. `GL_FRAMEBUFFER_SRGB` is disabled while drawing, so the UI blends in sRGB space like the other backends. Sampler unit 0 is unbound, so an app sampler can't override the filtering.
- **Scissor.** GL's origin is bottom-left: `y = framebufferHeight - clip.max.y`.
- **Verified:** NVIDIA and Mesa drivers, desktop GL and ES, through EGL with SDL's offscreen driver. A state-restore check (25 values) and `glGetError` came back clean.
