package main

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"sync"
)

var (
	spriteSetRE     = regexp.MustCompile(`(?s)inline\s+constexpr\s+Sprite4bpp\s+(k[A-Za-z0-9]+)\s*\[\s*\d*\s*\]\s*=\s*\{(.*?)\};`)
	spriteEntryRE   = regexp.MustCompile(`\{\s*(k[A-Za-z0-9]+)\s*,\s*([A-Za-z][A-Za-z0-9]*)\s*,\s*(k[A-Za-z0-9]+)\s*,\s*(k[A-Za-z0-9]+)\s*,\s*(\d+)\s*\}`)
	camelBoundaryRE = regexp.MustCompile(`([a-z0-9])([A-Z])`)
	hexValueRE      = regexp.MustCompile(`(?i)0x([0-9a-f]{1,4})`)
)

var colorNames = []string{
	"Black", "White", "Navy", "Blue", "Cyan", "DarkGreen", "Green",
	"LightGreen", "Yellow", "Orange", "LightRed", "Red", "DarkRed",
	"Purple", "Magenta", "Gray",
}

var colorEnumValues = []uint16{
	0x0000, 0xFFFF, 0x1907, 0x025F, 0x061F, 0x13C2, 0x3648,
	0xA7F3, 0xFEA0, 0xFCE3, 0xC3FF, 0xB884, 0x6822, 0x7977,
	0xCE79, 0x8C71,
}

type spriteEditor struct {
	root string
	mu   sync.Mutex
}

type sprite struct {
	ID          string   `json:"id"`
	Name        string   `json:"name"`
	Header      string   `json:"header"`
	Width       int      `json:"width"`
	Height      int      `json:"height"`
	Pixels      []int    `json:"pixels"`
	Palette     []uint16 `json:"palette"`
	PaletteSize int      `json:"paletteSize"`
	Revision    string   `json:"revision"`

	headerPath    string
	dataSymbol    string
	paletteSymbol string
	paletteFormat string
}

type spriteUpdate struct {
	Revision string   `json:"revision"`
	Pixels   []int    `json:"pixels"`
	Palette  []uint16 `json:"palette"`
}

var errStaleRevision = errors.New("sprite header changed since it was loaded; reload before saving")

func (e *spriteEditor) loadSprites() ([]sprite, error) {
	gameDir := filepath.Join(e.root, "src", "game")
	headers, err := filepath.Glob(filepath.Join(gameDir, "*Sprites.h"))
	if err != nil {
		return nil, err
	}
	var result []sprite
	for _, path := range headers {
		sourceBytes, err := os.ReadFile(path)
		if err != nil {
			return nil, fmt.Errorf("read %s: %w", path, err)
		}
		parsed, err := parseSpriteHeader(string(sourceBytes), filepath.ToSlash(strings.TrimPrefix(path, e.root+"/")), revisionOf(sourceBytes))
		if err != nil {
			return nil, err
		}
		result = append(result, parsed...)
	}
	sort.Slice(result, func(i, j int) bool {
		if result[i].Header != result[j].Header {
			return result[i].Header < result[j].Header
		}
		return result[i].Name < result[j].Name
	})
	if len(result) == 0 {
		return nil, fmt.Errorf("no Sprite4bpp descriptors found under src/game")
	}
	return result, nil
}

func parseSpriteHeader(source, header, revision string) ([]sprite, error) {
	var result []sprite
	for _, set := range spriteSetRE.FindAllStringSubmatch(source, -1) {
		setName := set[1]
		frameIndex := 0
		for _, entry := range spriteEntryRE.FindAllStringSubmatch(set[2], -1) {
			frameIndex++
			dataSymbol, paletteSymbol := entry[1], entry[2]
			if paletteSymbol == "trexPaletteIndices" {
				paletteSymbol = "trexRgb565Palette"
			}
			width, err := resolveIntConstant(source, entry[3])
			if err != nil {
				return nil, fmt.Errorf("%s: %w", header, err)
			}
			height, err := resolveIntConstant(source, entry[4])
			if err != nil {
				return nil, fmt.Errorf("%s: %w", header, err)
			}
			paletteSize, _ := strconv.Atoi(entry[5])
			if width < 1 || height < 1 || width*height%2 != 0 || paletteSize != 16 {
				return nil, fmt.Errorf("%s: unsupported sprite %s", header, setName)
			}
			data, err := readHexArray(source, "uint8_t", dataSymbol)
			if err != nil {
				return nil, fmt.Errorf("%s: %w", header, err)
			}
			if len(data) != width*height/2 {
				return nil, fmt.Errorf("%s: %s has %d bytes; want %d", header, dataSymbol, len(data), width*height/2)
			}
			palette, paletteFormat, err := readPalette(source, paletteSymbol)
			if err != nil {
				return nil, fmt.Errorf("%s: %w", header, err)
			}
			pixels, err := unpack4bpp(data, width*height)
			if err != nil {
				return nil, err
			}
			baseID := spriteID(setName)
			id := fmt.Sprintf("%s-frame-%d", baseID, frameIndex)
			result = append(result, sprite{
				ID:            id,
				Name:          fmt.Sprintf("%s Frame %d", spriteName(baseID), frameIndex),
				Header:        header,
				Width:         width,
				Height:        height,
				Pixels:        pixels,
				Palette:       palette,
				PaletteSize:   paletteSize,
				Revision:      revision,
				headerPath:    header,
				dataSymbol:    dataSymbol,
				paletteSymbol: paletteSymbol,
				paletteFormat: paletteFormat,
			})
		}
	}
	return result, nil
}

func resolveIntConstant(source, symbol string) (int, error) {
	pattern := regexp.MustCompile(`(?m)inline\s+constexpr\s+uint8_t\s+` +
		regexp.QuoteMeta(symbol) + `\s*=\s*(\d+)\s*;`)
	match := pattern.FindStringSubmatch(source)
	if match == nil {
		return 0, fmt.Errorf("constant %s not found", symbol)
	}
	value, err := strconv.Atoi(match[1])
	if err != nil {
		return 0, fmt.Errorf("constant %s is invalid", symbol)
	}
	return value, nil
}

func readPalette(source, symbol string) ([]uint16, string, error) {
	if _, _, _, err := arrayBody(source, "uint16_t", symbol); err == nil {
		values, err := readHexArray(source, "uint16_t", symbol)
		if err != nil {
			return nil, "", err
		}
		if len(values) != 16 {
			return nil, "", fmt.Errorf("%s has %d colors; want 16", symbol, len(values))
		}
		return values, "rgb565", nil
	}
	body, _, _, err := arrayBody(source, "Color", symbol)
	if err != nil {
		return nil, "", fmt.Errorf("palette %s not found", symbol)
	}
	names := regexp.MustCompile(`Color::([A-Za-z]+)`).FindAllStringSubmatch(body, -1)
	if len(names) != 16 {
		return nil, "", fmt.Errorf("%s has %d colors; want 16", symbol, len(names))
	}
	values := make([]uint16, 16)
	for i, match := range names {
		found := false
		for j, name := range colorNames {
			if match[1] == name {
				values[i] = colorEnumValues[j]
				found = true
				break
			}
		}
		if !found {
			switch match[1] {
			case "DarkBlue":
				values[i] = colorEnumValues[2]
			case "LightBlue", "LightCyan":
				values[i] = colorEnumValues[3]
			case "Teal":
				values[i] = colorEnumValues[4]
			case "Brown", "Maroon":
				values[i] = colorEnumValues[12]
			case "Pink", "LightPurple":
				values[i] = colorEnumValues[10]
			case "LightGray", "DarkGray", "MidGray", "Silver":
				values[i] = colorEnumValues[15]
			default:
				values[i] = 0
			}
		}
	}
	return values, "enum", nil
}

func (e *spriteEditor) saveSprite(id string, update spriteUpdate) (sprite, error) {
	sprites, err := e.loadSprites()
	if err != nil {
		return sprite{}, err
	}
	var selected *sprite
	for i := range sprites {
		if sprites[i].ID == id {
			selected = &sprites[i]
			break
		}
	}
	if selected == nil {
		return sprite{}, fmt.Errorf("unknown sprite %q", id)
	}
	if selected.Revision != update.Revision {
		return sprite{}, errStaleRevision
	}
	if len(update.Pixels) != selected.Width*selected.Height {
		return sprite{}, fmt.Errorf("pixel count is %d; want %d", len(update.Pixels), selected.Width*selected.Height)
	}
	if len(update.Palette) != 16 {
		return sprite{}, fmt.Errorf("palette has %d colors; want 16", len(update.Palette))
	}
	pixels := make([]uint8, len(update.Pixels))
	for i, pixel := range update.Pixels {
		if pixel < 0 || pixel > 15 {
			return sprite{}, fmt.Errorf("invalid pixel index %d", pixel)
		}
		pixels[i] = uint8(pixel)
	}
	path := filepath.Join(e.root, filepath.FromSlash(selected.headerPath))
	sourceBytes, err := os.ReadFile(path)
	if err != nil {
		return sprite{}, err
	}
	if revisionOf(sourceBytes) != update.Revision {
		return sprite{}, errStaleRevision
	}
	source := string(sourceBytes)
	packed, err := pack4bpp(pixels)
	if err != nil {
		return sprite{}, err
	}
	source, err = replaceHexArray(source, "uint8_t", selected.dataSymbol, packed)
	if err != nil {
		return sprite{}, err
	}
	if selected.paletteFormat == "rgb565" {
		source, err = replaceHexArray(source, "uint16_t", selected.paletteSymbol, update.Palette)
	} else {
		names := make([]string, 16)
		for i, value := range update.Palette {
			names[i] = nearestColorName(value)
		}
		source, err = replaceColorPalette(source, selected.paletteSymbol, names)
	}
	if err != nil {
		return sprite{}, err
	}
	if source != string(sourceBytes) {
		if err := writeAtomically(path, []byte(source)); err != nil {
			return sprite{}, err
		}
	}
	updated, err := e.loadSprites()
	if err != nil {
		return sprite{}, err
	}
	for _, item := range updated {
		if item.ID == id {
			return item, nil
		}
	}
	return sprite{}, fmt.Errorf("saved sprite %q could not be reloaded", id)
}

func nearestColorName(rgb uint16) string {
	best := 0
	bestDistance := int(^uint(0) >> 1)
	for i, candidate := range colorEnumValues {
		dr := int((rgb>>11)&31) - int((candidate>>11)&31)
		dg := int((rgb>>5)&63) - int((candidate>>5)&63)
		db := int(rgb&31) - int(candidate&31)
		distance := dr*dr*2 + dg*dg + db*db*2
		if distance < bestDistance {
			bestDistance = distance
			best = i
		}
	}
	return colorNames[best]
}

func readHexArray(source, elementType, symbol string) ([]uint16, error) {
	body, _, _, err := arrayBody(source, elementType, symbol)
	if err != nil {
		return nil, err
	}
	matches := hexValueRE.FindAllStringSubmatch(body, -1)
	values := make([]uint16, 0, len(matches))
	for _, match := range matches {
		value, err := strconv.ParseUint(match[1], 16, 16)
		if err != nil {
			return nil, fmt.Errorf("%s contains invalid value %q", symbol, match[0])
		}
		values = append(values, uint16(value))
	}
	return values, nil
}

func arrayBody(source, elementType, symbol string) (body string, bodyStart, bodyEnd int, err error) {
	pattern := regexp.MustCompile(`(?s)inline\s+constexpr\s+` + regexp.QuoteMeta(elementType) +
		`\s+` + regexp.QuoteMeta(symbol) + `\s*(?:\[[^\]]*\])?\s*=\s*\{(.*?)\};`)
	match := pattern.FindStringSubmatchIndex(source)
	if match == nil {
		return "", 0, 0, fmt.Errorf("%s array not found", symbol)
	}
	return source[match[2]:match[3]], match[2], match[3], nil
}

func replaceHexArray(source, elementType, symbol string, values []uint16) (string, error) {
	_, start, end, err := arrayBody(source, elementType, symbol)
	if err != nil {
		return "", err
	}
	ending := "\n"
	if strings.Contains(source, "\r\n") {
		ending = "\r\n"
	}
	var body strings.Builder
	body.WriteString(ending)
	for i, value := range values {
		if i%12 == 0 {
			if i != 0 {
				body.WriteString(ending)
			}
			body.WriteString("    ")
		} else {
			body.WriteString(" ")
		}
		if elementType == "uint8_t" {
			fmt.Fprintf(&body, "0x%02X", value)
		} else {
			fmt.Fprintf(&body, "0x%04X", value)
		}
		if i < len(values)-1 {
			body.WriteString(",")
		}
	}
	body.WriteString("," + ending + "    ")
	return source[:start] + body.String() + source[end:], nil
}

func replaceColorPalette(source, symbol string, names []string) (string, error) {
	body, start, end, err := arrayBody(source, "Color", symbol)
	if err != nil {
		return "", err
	}
	_ = body
	ending := "\n"
	if strings.Contains(source, "\r\n") {
		ending = "\r\n"
	}
	var replacement strings.Builder
	replacement.WriteString(ending)
	for i, name := range names {
		if i%4 == 0 {
			if i != 0 {
				replacement.WriteString(ending)
			}
			replacement.WriteString("    ")
		} else {
			replacement.WriteString(" ")
		}
		fmt.Fprintf(&replacement, "Color::%s", name)
		if i < len(names)-1 {
			replacement.WriteString(",")
		}
	}
	replacement.WriteString("," + ending + "    ")
	return source[:start] + replacement.String() + source[end:], nil
}

func unpack4bpp(data []uint16, pixelCount int) ([]int, error) {
	if pixelCount < 0 || len(data) != (pixelCount+1)/2 {
		return nil, errors.New("invalid 4bpp data length")
	}
	pixels := make([]int, pixelCount)
	for i := range pixels {
		value := data[i/2]
		if i%2 == 0 {
			pixels[i] = int(value & 0x0F)
		} else {
			pixels[i] = int((value >> 4) & 0x0F)
		}
	}
	return pixels, nil
}

func pack4bpp(pixels []uint8) ([]uint16, error) {
	if len(pixels)%2 != 0 {
		return nil, errors.New("4bpp pixel count must be even")
	}
	packed := make([]uint16, len(pixels)/2)
	for i := 0; i < len(pixels); i += 2 {
		packed[i/2] = uint16(pixels[i]) | uint16(pixels[i+1])<<4
	}
	return packed, nil
}

func spriteID(symbol string) string {
	symbol = strings.TrimSuffix(symbol, "Frames")
	symbol = strings.TrimSuffix(symbol, "Frame")
	symbol = strings.TrimPrefix(symbol, "k")
	id := strings.ToLower(camelBoundaryRE.ReplaceAllString(symbol, "$1-$2"))
	return id
}

func spriteName(id string) string {
	parts := strings.Split(id, "-")
	for i, part := range parts {
		if len(part) > 0 {
			parts[i] = strings.ToUpper(part[:1]) + part[1:]
		}
	}
	return strings.Join(parts, " ")
}

func revisionOf(source []byte) string {
	sum := sha256.Sum256(source)
	return hex.EncodeToString(sum[:])
}

func writeAtomically(path string, replacement []byte) error {
	info, err := os.Stat(path)
	if err != nil {
		return err
	}
	file, err := os.CreateTemp(filepath.Dir(path), ".sprite-editor-*.tmp")
	if err != nil {
		return err
	}
	tempPath := file.Name()
	defer os.Remove(tempPath)
	if err := file.Chmod(info.Mode().Perm()); err != nil {
		_ = file.Close()
		return err
	}
	if _, err := file.Write(replacement); err != nil {
		_ = file.Close()
		return err
	}
	if err := file.Sync(); err != nil {
		_ = file.Close()
		return err
	}
	if err := file.Close(); err != nil {
		return err
	}
	return os.Rename(tempPath, path)
}

func (e *spriteEditor) handleSprites(w http.ResponseWriter, r *http.Request) {
	if r.Method != http.MethodGet {
		http.Error(w, "method not allowed", http.StatusMethodNotAllowed)
		return
	}
	e.mu.Lock()
	defer e.mu.Unlock()
	sprites, err := e.loadSprites()
	if err != nil {
		writeAPIError(w, http.StatusInternalServerError, err)
		return
	}
	writeJSON(w, http.StatusOK, sprites)
}

func (e *spriteEditor) handleSprite(w http.ResponseWriter, r *http.Request) {
	id := strings.TrimPrefix(r.URL.Path, "/api/sprites/")
	if id == "" || strings.Contains(id, "/") {
		http.NotFound(w, r)
		return
	}
	if r.Method != http.MethodPut {
		http.Error(w, "method not allowed", http.StatusMethodNotAllowed)
		return
	}
	r.Body = http.MaxBytesReader(w, r.Body, 4<<20)
	decoder := json.NewDecoder(r.Body)
	decoder.DisallowUnknownFields()
	var update spriteUpdate
	if err := decoder.Decode(&update); err != nil {
		writeAPIError(w, http.StatusBadRequest, fmt.Errorf("decode update: %w", err))
		return
	}
	if err := decoder.Decode(&struct{}{}); err != io.EOF {
		writeAPIError(w, http.StatusBadRequest, errors.New("request must contain one JSON object"))
		return
	}
	e.mu.Lock()
	defer e.mu.Unlock()
	updated, err := e.saveSprite(id, update)
	switch {
	case errors.Is(err, errStaleRevision):
		writeAPIError(w, http.StatusConflict, err)
	case err != nil:
		writeAPIError(w, http.StatusBadRequest, err)
	default:
		writeJSON(w, http.StatusOK, updated)
	}
}

func writeJSON(w http.ResponseWriter, status int, value any) {
	w.Header().Set("Content-Type", "application/json; charset=utf-8")
	w.Header().Set("Cache-Control", "no-store")
	w.WriteHeader(status)
	if err := json.NewEncoder(w).Encode(value); err != nil {
		fmt.Fprintf(os.Stderr, "write JSON: %v\n", err)
	}
}

func writeAPIError(w http.ResponseWriter, status int, err error) {
	writeJSON(w, status, map[string]string{"error": err.Error()})
}
