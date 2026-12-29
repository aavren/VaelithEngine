# Editor

The interface is Obsidian: graphite panels, square controls, and muted purple only for selection, the active tab and focus. The mark is the geometric V in `docs/vaelith.svg`.

Scene and Code keep separate dock layouts. Switching is a one-shot toolbar action. Do not force a panel to take focus every frame.

## Scale

Ctrl++ and Ctrl+= increase scale. Ctrl+- decreases it. Ctrl+0 resets it. In Code these shortcuts change the code font. Elsewhere they change the editor. Both values are saved, from 75% to 200%. Fonts are rebuilt. The framebuffer is not stretched. The shortcuts do not run while gameplay owns the keyboard.

## Code

Ctrl+S formats the active C++ file when format on save is enabled, then saves it. Ctrl+Shift+S saves every open file. Ctrl+Shift+I formats the document. Ctrl+K formats the selection. Formatting uses clang-format and the project's `.clang-format`. It is one undo step and keeps the caret. If clang-format is not on PATH, the file is saved and the editor says so.

Completion opens while typing. It matches prefixes, case, underscores and CamelCase, then replaces the incomplete token with the real identifier. Enter or Tab accepts. Escape dismisses. Ctrl+Space asks again. Arrow keys move the selection without taking focus from the caret.

Create a script from the Code explorer or by right-clicking an object and choosing **Create and attach C++ script**. A `.lua` file can still be seen, but attaching or playing it explains that Lua is unsupported and does not delete the file.
