package main

import (
	"embed"
	"flag"
	"fmt"
	"io/fs"
	"log"
	"net"
	"net/http"
	"os"
	"path/filepath"
	"time"
)

//go:embed web/*
var webFiles embed.FS

func main() {
	rootFlag := flag.String("root", "", "project root (defaults to the nearest parent containing src/game/DinoSprites.h)")
	addrFlag := flag.String("addr", "127.0.0.1:8765", "local address to serve on")
	flag.Parse()

	root := *rootFlag
	if root == "" {
		found, err := findProjectRoot()
		if err != nil {
			log.Fatal(err)
		}
		root = found
	}
	root, err := filepath.Abs(root)
	if err != nil {
		log.Fatal(err)
	}

	editor := &spriteEditor{root: root}
	if _, err := editor.loadSprites(); err != nil {
		log.Fatalf("load project sprites: %v", err)
	}

	staticFiles, err := fs.Sub(webFiles, "web")
	if err != nil {
		log.Fatal(err)
	}

	mux := http.NewServeMux()
	mux.HandleFunc("/api/sprites", editor.handleSprites)
	mux.HandleFunc("/api/sprites/", editor.handleSprite)
	mux.Handle("/", http.FileServer(http.FS(staticFiles)))

	server := &http.Server{
		Addr:              *addrFlag,
		Handler:           mux,
		ReadHeaderTimeout: 5 * time.Second,
	}
	listener, err := net.Listen("tcp", *addrFlag)
	if err != nil {
		log.Fatal(err)
	}
	fmt.Printf("Sprite editor for %s\nOpen http://%s in your browser (Ctrl+C to stop).\n", root, *addrFlag)
	log.Fatal(server.Serve(listener))
}

func findProjectRoot() (string, error) {
	dir, err := os.Getwd()
	if err != nil {
		return "", err
	}
	for {
		if _, err := os.Stat(filepath.Join(dir, "src", "game", "DinoSprites.h")); err == nil {
			return dir, nil
		}
		parent := filepath.Dir(dir)
		if parent == dir {
			return "", fmt.Errorf("could not find project root; pass -root PATH")
		}
		dir = parent
	}
}
