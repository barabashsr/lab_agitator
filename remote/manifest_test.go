package main

import (
	"encoding/json"
	"fmt"
	"image/png"
	"net/http/httptest"
	"testing"
)

func TestAppIdentity(t *testing.T) {
	b := new(Bridge)
	get := func(path string) *httptest.ResponseRecorder {
		w := httptest.NewRecorder()
		b.ServeHTTP(w, httptest.NewRequest("GET", path, nil))
		return w
	}
	var manifest struct {
		ID, Scope string
		StartURL  string `json:"start_url"`
		Icons     []struct{ Src, Sizes, Purpose string }
	}
	m := get("/manifest.webmanifest")
	if m.Header().Get("Content-Type") != "application/manifest+json" || json.Unmarshal(m.Body.Bytes(), &manifest) != nil ||
		manifest.ID != "/agitator/" || manifest.Scope != manifest.ID || manifest.StartURL != manifest.ID || len(manifest.Icons) != 3 {
		t.Fatal("missing dedicated app identity or launch scope")
	}
	for _, icon := range manifest.Icons {
		response := get("/" + icon.Src)
		config, err := png.DecodeConfig(response.Body)
		if err != nil || fmt.Sprintf("%dx%d", config.Width, config.Height) != icon.Sizes {
			t.Fatal("invalid icon", icon.Src)
		}
	}
	worker := get("/sw.js")
	if worker.Header().Get("Content-Type") != "text/javascript" || worker.Header().Get("Service-Worker-Allowed") != "" {
		t.Fatal("worker must inherit its directory scope")
	}
	if get("/other").Code != 404 {
		t.Fatal("unlisted resource served")
	}
}
