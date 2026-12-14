const spriteList = document.querySelector("#sprite-list");
const canvas = document.querySelector("#sprite-canvas");
const context = canvas.getContext("2d");
const nameElement = document.querySelector("#sprite-name");
const metaElement = document.querySelector("#sprite-meta");
const paletteElement = document.querySelector("#palette");
const colorInput = document.querySelector("#color-input");
const colorValue = document.querySelector("#color-value");
const saveButton = document.querySelector("#save");
const undoButton = document.querySelector("#undo");
const statusElement = document.querySelector("#status");
const zoomInput = document.querySelector("#zoom");
const zoomValue = document.querySelector("#zoom-value");
const themeInput = document.querySelector("#theme-input");
const applyThemeButton = document.querySelector("#apply-theme");

let sprites = [];
let current = null;
let original = null;
let activeIndex = 1;
let tool = "pencil";
let scale = Number(zoomInput.value);
let painting = false;
let lastPixel = null;
let undoPixels = null;

function clone(value) {
  return JSON.parse(JSON.stringify(value));
}

function setStatus(message, kind = "") {
  statusElement.textContent = message;
  statusElement.className = `status ${kind}`.trim();
}

function rgb565ToHex(value) {
  const red = Math.round(((value >> 11) & 31) * 255 / 31);
  const green = Math.round(((value >> 5) & 63) * 255 / 63);
  const blue = Math.round((value & 31) * 255 / 31);
  return `#${[red, green, blue].map(channel => channel.toString(16).padStart(2, "0")).join("")}`;
}

function hexToRgb565(hex) {
  const red = parseInt(hex.slice(1, 3), 16);
  const green = parseInt(hex.slice(3, 5), 16);
  const blue = parseInt(hex.slice(5, 7), 16);
  return (Math.round(red * 31 / 255) << 11)
    | (Math.round(green * 63 / 255) << 5)
    | Math.round(blue * 31 / 255);
}

function hexToHsl(hex) {
  const red = parseInt(hex.slice(1, 3), 16) / 255;
  const green = parseInt(hex.slice(3, 5), 16) / 255;
  const blue = parseInt(hex.slice(5, 7), 16) / 255;
  const max = Math.max(red, green, blue);
  const min = Math.min(red, green, blue);
  let hue = 0;
  let saturation = 0;
  const lightness = (max + min) / 2;
  if (max !== min) {
    const difference = max - min;
    saturation = lightness > 0.5
      ? difference / (2 - max - min)
      : difference / (max + min);
    if (max === red) hue = (green - blue) / difference + (green < blue ? 6 : 0);
    else if (max === green) hue = (blue - red) / difference + 2;
    else hue = (red - green) / difference + 4;
    hue /= 6;
  }
  return { h: hue * 360, s: saturation, l: lightness };
}

function hslToRgb565(hue, saturation, lightness) {
  const h = ((hue % 360) + 360) % 360 / 360;
  const s = Math.max(0, Math.min(1, saturation));
  const l = Math.max(0, Math.min(1, lightness));
  const hueToRgb = (p, q, t) => {
    if (t < 0) t += 1;
    if (t > 1) t -= 1;
    if (t < 1 / 6) return p + (q - p) * 6 * t;
    if (t < 1 / 2) return q;
    if (t < 2 / 3) return p + (q - p) * (2 / 3 - t) * 6;
    return p;
  };
  let red;
  let green;
  let blue;
  if (s === 0) {
    red = green = blue = l;
  } else {
    const q = l < 0.5 ? l * (1 + s) : l + s - l * s;
    const p = 2 * l - q;
    red = hueToRgb(p, q, h + 1 / 3);
    green = hueToRgb(p, q, h);
    blue = hueToRgb(p, q, h - 1 / 3);
  }
  const to565 = (r, g, b) =>
    (Math.round(r * 31) << 11)
    | (Math.round(g * 63) << 5)
    | Math.round(b * 31);
  return to565(red, green, blue);
}

function isDirty() {
  if (!current || !original) return false;
  return current.pixels.some((pixel, index) => pixel !== original.pixels[index])
    || current.palette.some((color, index) => color !== original.palette[index]);
}

function updateSaveState() {
  saveButton.disabled = !isDirty();
  nameElement.textContent = current ? `${current.name}${isDirty() ? " •" : ""}` : "Loading sprites…";
}

function renderSpriteList() {
  spriteList.replaceChildren();
  for (const sprite of sprites) {
    const button = document.createElement("button");
    button.className = `sprite-button${current?.id === sprite.id ? " active" : ""}`;
    button.type = "button";
    button.innerHTML = `<strong></strong><span></span>`;
    button.querySelector("strong").textContent = sprite.name;
    button.querySelector("span").textContent = `${sprite.header} · ${sprite.width}×${sprite.height}`;
    button.addEventListener("click", () => selectSprite(sprite.id));
    spriteList.append(button);
  }
}

function selectSprite(id) {
  if (current && isDirty() && !confirm("Discard unsaved changes?")) return;
  const sprite = sprites.find(item => item.id === id);
  if (!sprite) return;
  current = clone(sprite);
  original = clone(sprite);
  activeIndex = Math.min(1, current.paletteSize - 1);
  undoPixels = null;
  nameElement.textContent = current.name;
  metaElement.textContent = `${current.width}×${current.height} pixels · ${current.header}`;
  renderSpriteList();
  renderPalette();
  drawCanvas();
  updateSaveState();
  setStatus("Ready");
}

function renderPalette() {
  if (!current) return;
  paletteElement.replaceChildren();
  for (let index = 0; index < current.paletteSize; index++) {
    const swatch = document.createElement("button");
    swatch.type = "button";
    swatch.className = `swatch${index === 0 ? " transparent" : ""}${index === activeIndex ? " active" : ""}`;
    swatch.title = index === 0 ? "0 · Transparent" : `${index} · ${rgb565ToHex(current.palette[index])}`;
    if (index !== 0) swatch.style.backgroundColor = rgb565ToHex(current.palette[index]);
    swatch.addEventListener("click", () => {
      activeIndex = index;
      renderPalette();
      updateColorEditor();
      drawCanvas();
    });
    paletteElement.append(swatch);
  }
  updateColorEditor();
}

function updateColorEditor() {
  const transparent = activeIndex === 0;
  colorInput.disabled = transparent;
  colorInput.value = transparent ? "#ffffff" : rgb565ToHex(current.palette[activeIndex]);
  colorValue.textContent = transparent ? "Transparent" : `#${current.palette[activeIndex].toString(16).padStart(4, "0").toUpperCase()}`;
}

function drawCanvas() {
  if (!current) return;
  canvas.width = current.width * scale;
  canvas.height = current.height * scale;
  context.imageSmoothingEnabled = false;

  for (let y = 0; y < current.height; y++) {
    for (let x = 0; x < current.width; x++) {
      const index = current.pixels[y * current.width + x];
      const px = x * scale;
      const py = y * scale;
      if (index === 0) {
        const half = Math.max(2, Math.floor(scale / 2));
        context.fillStyle = "#e1e4e6";
        context.fillRect(px, py, scale, scale);
        context.fillStyle = "#aab2b8";
        context.fillRect(px, py, half, half);
        context.fillRect(px + half, py + half, scale - half, scale - half);
      } else {
        context.fillStyle = rgb565ToHex(current.palette[index]);
        context.fillRect(px, py, scale, scale);
      }
    }
  }

  if (scale >= 7) {
    context.beginPath();
    context.strokeStyle = "rgba(10, 18, 24, .33)";
    context.lineWidth = 1;
    for (let x = 0; x <= current.width; x++) {
      const edge = x * scale + 0.5;
      context.moveTo(edge, 0);
      context.lineTo(edge, canvas.height);
    }
    for (let y = 0; y <= current.height; y++) {
      const edge = y * scale + 0.5;
      context.moveTo(0, edge);
      context.lineTo(canvas.width, edge);
    }
    context.stroke();
  }
}

function canvasPixel(event) {
  const bounds = canvas.getBoundingClientRect();
  const x = Math.floor((event.clientX - bounds.left) * canvas.width / bounds.width / scale);
  const y = Math.floor((event.clientY - bounds.top) * canvas.height / bounds.height / scale);
  if (x < 0 || y < 0 || x >= current.width || y >= current.height) return null;
  return { x, y };
}

function setPixel(x, y, value) {
  const position = y * current.width + x;
  if (current.pixels[position] === value) return;
  current.pixels[position] = value;
  drawCanvas();
}

function drawSegment(from, to, value) {
  let x = from.x;
  let y = from.y;
  const dx = Math.abs(to.x - x);
  const sx = x < to.x ? 1 : -1;
  const dy = -Math.abs(to.y - y);
  const sy = y < to.y ? 1 : -1;
  let error = dx + dy;
  while (true) {
    setPixel(x, y, value);
    if (x === to.x && y === to.y) break;
    const twiceError = 2 * error;
    if (twiceError >= dy) {
      error += dy;
      x += sx;
    }
    if (twiceError <= dx) {
      error += dx;
      y += sy;
    }
  }
}

canvas.addEventListener("pointerdown", event => {
  if (!current) return;
  const point = canvasPixel(event);
  if (!point) return;
  if (tool === "picker" && event.button !== 2) {
    activeIndex = current.pixels[point.y * current.width + point.x];
    renderPalette();
    drawCanvas();
    return;
  }
  painting = true;
  canvas.setPointerCapture(event.pointerId);
  undoPixels = current.pixels.slice();
  lastPixel = point;
  drawSegment(point, point, event.button === 2 ? 0 : activeIndex);
  undoButton.disabled = false;
});

canvas.addEventListener("pointermove", event => {
  if (!painting) return;
  const point = canvasPixel(event);
  if (!point) return;
  drawSegment(lastPixel, point, event.buttons === 2 ? 0 : activeIndex);
  lastPixel = point;
});

function stopPainting() {
  painting = false;
  lastPixel = null;
  updateSaveState();
}
canvas.addEventListener("pointerup", stopPainting);
canvas.addEventListener("pointercancel", stopPainting);
canvas.addEventListener("contextmenu", event => event.preventDefault());

document.querySelectorAll(".tool[data-tool]").forEach(button => {
  button.addEventListener("click", () => {
    tool = button.dataset.tool;
    document.querySelectorAll(".tool[data-tool]").forEach(item => item.classList.toggle("active", item === button));
  });
});

undoButton.addEventListener("click", () => {
  if (!undoPixels) return;
  current.pixels = undoPixels;
  undoPixels = null;
  undoButton.disabled = true;
  drawCanvas();
  updateSaveState();
});

zoomInput.addEventListener("input", () => {
  scale = Number(zoomInput.value);
  zoomValue.textContent = `${scale}×`;
  drawCanvas();
});

colorInput.addEventListener("input", () => {
  if (!current || activeIndex === 0) return;
  current.palette[activeIndex] = hexToRgb565(colorInput.value);
  renderPalette();
  drawCanvas();
  updateSaveState();
});

applyThemeButton.addEventListener("click", () => {
  if (!current) return;
  const theme = hexToHsl(themeInput.value);
  const saturation = Math.max(0.55, theme.s);
  const hue = theme.h;
  const palette = [0];
  palette.push(hexToRgb565("#ffffff")); // 1 White
  palette.push(hslToRgb565(hue + 8, saturation * 0.75, 0.20)); // 2 Navy
  palette.push(hslToRgb565(hue, saturation * 0.80, 0.38)); // 3 Blue
  palette.push(hslToRgb565(hue, saturation, 0.62)); // 4 Cyan
  palette.push(hslToRgb565(hue - 12, saturation * 0.70, 0.25)); // 5 Dark green
  palette.push(hslToRgb565(hue - 8, saturation * 0.82, 0.43)); // 6 Green
  palette.push(hslToRgb565(hue - 4, saturation * 0.72, 0.72)); // 7 Light green
  palette.push(hslToRgb565(hue + 35, saturation * 0.95, 0.58)); // 8 Yellow
  palette.push(hslToRgb565(hue + 24, saturation, 0.60)); // 9 Orange
  palette.push(hslToRgb565(hue + 315, saturation * 0.80, 0.70)); // 10 Light red
  palette.push(hslToRgb565(hue + 320, saturation, 0.48)); // 11 Red
  palette.push(hslToRgb565(hue + 325, saturation * 0.82, 0.28)); // 12 Dark red
  palette.push(hslToRgb565(hue + 270, saturation * 0.72, 0.38)); // 13 Purple
  palette.push(hslToRgb565(hue + 300, saturation * 0.85, 0.55)); // 14 Magenta
  palette.push(hslToRgb565(hue, 0.12, 0.52)); // 15 Gray
  current.palette = palette;
  renderPalette();
  drawCanvas();
  updateSaveState();
  setStatus("Theme applied to every color in this palette.", "success");
});

document.querySelector("#reload").addEventListener("click", loadSprites);
saveButton.addEventListener("click", async () => {
  if (!current || !isDirty()) return;
  saveButton.disabled = true;
  setStatus("Saving header…");
  try {
    const response = await fetch(`/api/sprites/${encodeURIComponent(current.id)}`, {
      method: "PUT",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        revision: current.revision,
        pixels: current.pixels,
        palette: current.palette,
      }),
    });
    const result = await response.json();
    if (!response.ok) throw new Error(result.error || `Save failed (${response.status})`);
    const savedID = current.id;
    current = result;
    original = clone(result);
    undoPixels = null;
    undoButton.disabled = true;
    const refreshed = await fetch("/api/sprites", { cache: "no-store" });
    if (!refreshed.ok) throw new Error(`Could not refresh sprite list (${refreshed.status})`);
    sprites = await refreshed.json();
    renderSpriteList();
    selectSprite(savedID);
    setStatus("Saved directly to the C++ header.", "success");
  } catch (error) {
    setStatus(error.message, "error");
    saveButton.disabled = false;
  }
});

async function loadSprites() {
  if (current && isDirty() && !confirm("Discard unsaved changes and reload?")) return;
  setStatus("Loading project sprites…");
  try {
    const response = await fetch("/api/sprites", { cache: "no-store" });
    if (!response.ok) throw new Error(`Could not load sprites (${response.status})`);
    sprites = await response.json();
    renderSpriteList();
    if (current && sprites.some(sprite => sprite.id === current.id)) {
      const currentID = current.id;
      current = null;
      selectSprite(currentID);
    } else if (sprites.length > 0) {
      current = null;
      selectSprite(sprites[0].id);
    } else {
      setStatus("No sprites found.", "error");
    }
  } catch (error) {
    setStatus(error.message, "error");
    nameElement.textContent = "Could not load sprites";
  }
}

window.addEventListener("beforeunload", event => {
  if (isDirty()) {
    event.preventDefault();
    event.returnValue = "";
  }
});

loadSprites();
