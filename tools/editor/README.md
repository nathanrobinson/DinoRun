# Sprite editor

This dependency-free Go web app edits the 4bpp sprites in `src/game/DinoSprites.h`,
`src/game/EnemySprites.h`, and `src/game/TrexSprites.h`.

## Run

From the project root:

```sh
cd tools/editor
go run .
```

Open the printed `http://127.0.0.1:8765` URL. The server binds to loopback only.
Use `-root PATH` when launching outside the project tree, or `-addr HOST:PORT`
to select another local port.

Select a sprite, choose a palette swatch, then drag on the canvas to paint.
Index 0 is transparent; right-click also erases. The color picker edits the
selected palette entry. The Theme picker generates a coordinated 16-color
palette for the selected sprite sheet, so every swatch changes together.
Save writes that frame and shared palette back to its existing header.

## Build and test

```sh
go test ./...
go build -o sprite-editor .
```

The generated executable is cross-platform; it requires a modern browser to
display the editor.
