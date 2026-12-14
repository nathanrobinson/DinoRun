package main

import (
	"bytes"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"path/filepath"
	"strings"
	"testing"
)

func TestLoadProjectSprites(t *testing.T) {
	editor := &spriteEditor{root: filepath.Clean("../..")}
	sprites, err := editor.loadSprites()
	if err != nil {
		t.Fatal(err)
	}
	if len(sprites) == 0 {
		t.Fatal("no sprites loaded")
	}
	seen := make(map[string]bool)
	for _, item := range sprites {
		if seen[item.ID] {
			t.Errorf("duplicate sprite id %q", item.ID)
		}
		seen[item.ID] = true
		if len(item.Pixels) != item.Width*item.Height {
			t.Errorf("%s has %d pixels; want %d", item.ID, len(item.Pixels), item.Width*item.Height)
		}
		if len(item.Palette) != 16 {
			t.Errorf("%s has %d palette entries; want 16", item.ID, len(item.Palette))
		}
	}
	if !seen["dino-walking-frame-1"] {
		t.Fatalf("Dino walking sprite not found; ids=%v", seen)
	}
	if !seen["pterodactyl-frame-1"] || !seen["megalodon-frame-1"] {
		t.Fatalf("enemy sprites not found")
	}
	if !seen["trex-frame-1"] {
		t.Fatalf("T-Rex sprite not found")
	}
}

func TestPacked4BPPRoundTrip(t *testing.T) {
	pixels := []uint8{0, 1, 2, 15, 8, 7}
	packed, err := pack4bpp(pixels)
	if err != nil {
		t.Fatal(err)
	}
	values, err := unpack4bpp(packed, len(pixels))
	if err != nil {
		t.Fatal(err)
	}
	for i, value := range values {
		if value != int(pixels[i]) {
			t.Fatalf("pixel %d = %d; want %d", i, value, pixels[i])
		}
	}
}

func TestReplaceUint8ArrayUsesByteValues(t *testing.T) {
	source := "inline constexpr uint8_t kFrame[] = {0x00, 0xAA};"
	replaced, err := replaceHexArray(source, "uint8_t", "kFrame", []uint16{0x12, 0xAB})
	if err != nil {
		t.Fatal(err)
	}
	if strings.Contains(replaced, "0x0012") || strings.Contains(replaced, "0x00AB") {
		t.Fatalf("byte array was formatted as 16-bit values: %s", replaced)
	}
	if !strings.Contains(replaced, "0x12") || !strings.Contains(replaced, "0xAB") {
		t.Fatalf("byte array values missing: %s", replaced)
	}
}

func TestReplaceArraysKeepCommaSeparatorsAcrossLines(t *testing.T) {
	byteValues := make([]uint16, 24)
	for i := range byteValues {
		byteValues[i] = uint16(i)
	}
	byteSource := "inline constexpr uint8_t kFrame[] = {0x00};"
	replacedBytes, err := replaceHexArray(byteSource, "uint8_t", "kFrame", byteValues)
	if err != nil {
		t.Fatal(err)
	}
	if !strings.Contains(replacedBytes, "0x0B,\n    0x0C") {
		t.Fatalf("byte array is missing a separator at the line break: %s", replacedBytes)
	}

	paletteSource := "inline constexpr Color palette[16] = {Color::Black};"
	paletteNames := make([]string, 16)
	for i := range paletteNames {
		paletteNames[i] = "Gray"
	}
	replacedPalette, err := replaceColorPalette(paletteSource, "palette", paletteNames)
	if err != nil {
		t.Fatal(err)
	}
	if !strings.Contains(replacedPalette, "Color::Gray,\n    Color::Gray") {
		t.Fatalf("palette is missing a separator at the line break: %s", replacedPalette)
	}
}

func TestSpriteHTTPGet(t *testing.T) {
	editor := &spriteEditor{root: filepath.Clean("../..")}
	request := httptest.NewRequest(http.MethodGet, "/api/sprites", nil)
	response := httptest.NewRecorder()
	editor.handleSprites(response, request)
	if response.Code != http.StatusOK {
		t.Fatalf("GET status = %d: %s", response.Code, response.Body.String())
	}
	var sprites []sprite
	if err := json.Unmarshal(response.Body.Bytes(), &sprites); err != nil {
		t.Fatal(err)
	}
	if len(sprites) == 0 {
		t.Fatal("GET returned no sprites")
	}
}

func TestSaveRequestDecoding(t *testing.T) {
	editor := &spriteEditor{root: filepath.Clean("../..")}
	update := spriteUpdate{Revision: "test", Pixels: []int{}, Palette: make([]uint16, 16)}
	body, err := json.Marshal(update)
	if err != nil {
		t.Fatal(err)
	}
	request := httptest.NewRequest(http.MethodPut, "/api/sprites/trex-frame-1", bytes.NewReader(body))
	response := httptest.NewRecorder()
	editor.handleSprite(response, request)
	if response.Code == http.StatusNotFound {
		t.Fatal("unexpected not found")
	}
}
