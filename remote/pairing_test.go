package main

import (
	"bytes"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"strings"
	"testing"
	"time"

	mqtt "github.com/mochi-mqtt/server/v2"
	"github.com/mochi-mqtt/server/v2/packets"
)

func testBridge(t *testing.T) *Bridge {
	a, err := loadAccess(bytes.Repeat([]byte{7}, 32), t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	now := time.Now()
	return &Bridge{access: a, connected: true, seen: now, state: Snapshot{Time: now.UnixMilli(), State: "stopped", OLED: true}, publish: func([]byte) error { return nil }}
}
func api(t *testing.T, b *Bridge, path, body string, c *http.Cookie, status int) *httptest.ResponseRecorder {
	t.Helper()
	method := "GET"
	if body != "" {
		method = "POST"
	}
	r := httptest.NewRequest(method, "/api/"+path, strings.NewReader(body))
	r.Header.Set("Content-Type", "application/json")
	r.Header.Set("X-Agitator-Request", "panel")
	if c != nil {
		r.AddCookie(c)
	}
	w := httptest.NewRecorder()
	b.ServeHTTP(w, r)
	if w.Code != status {
		t.Fatalf("%s returned %d, wanted %d: %s", path, w.Code, status, w.Body.String())
	}
	return w
}
func offerCode(b *Bridge, digits string, retain bool) {
	b.OnPublished(&mqtt.Client{ID: device}, packets.Packet{TopicName: prefix + "pair", Payload: []byte(digits), FixedHeader: packets.FixedHeader{Retain: retain}})
}
func TestOnlinePairing(t *testing.T) {
	b := testBridge(t)
	good := `{"mode":"online","code":"012"}`
	bad := `{"mode":"online","code":"013"}`
	api(t, b, "state", "", nil, 401)
	api(t, b, "wifi", "{}", nil, 401)
	api(t, b, "link", "{}", nil, 401)
	offerCode(b, "012", true)
	api(t, b, "pair", good, nil, 409)
	offerCode(b, "012", false)
	api(t, b, "pair", bad, nil, 409)
	api(t, b, "pair", good, nil, 409)
	offerCode(b, "012", false)
	b.access.until = time.Now().Add(-time.Second)
	api(t, b, "pair", good, nil, 409)
	offerCode(b, "012", false)
	offerCode(b, "cancel", false)
	api(t, b, "pair", good, nil, 409)
	offerCode(b, "012", false)
	w := api(t, b, "pair", good, nil, 200)
	api(t, b, "pair", good, nil, 409)
	c := w.Result().Cookies()[0]
	if c.Path != "/agitator/" || !c.Secure || !c.HttpOnly || c.SameSite != http.SameSiteStrictMode || c.MaxAge != 180*86400 {
		t.Fatal("unsafe cookie")
	}
	file, err := os.ReadFile(b.access.file)
	if err != nil || bytes.Contains(file, []byte(c.Value)) {
		t.Fatal("session storage")
	}
	b.access, err = loadAccess(b.access.secret, strings.TrimSuffix(b.access.file, "/sessions.json"))
	if err != nil {
		t.Fatal(err)
	}
	api(t, b, "state", "", c, 200)
	api(t, b, "link", `{"challenge":"0123456789abcdef01234567"}`, c, 400)
	link := api(t, b, "link", `{"challenge":"00000000000000000000000000000000"}`, c, 200)
	if !strings.Contains(link.Body.String(), hex.EncodeToString(b.access.mac("CTRL", make([]byte, 16)))) {
		t.Fatal("wrong direct key")
	}
	var list []Browser
	w = api(t, b, "devices", "", c, 200)
	if json.Unmarshal(w.Body.Bytes(), &list) != nil || len(list) != 1 || !list[0].Current {
		t.Fatal("missing browser")
	}
	api(t, b, "revoke", fmt.Sprintf(`{"id":%q}`, list[0].ID), c, 200)
	api(t, b, "state", "", c, 401)
	api(t, b, "link", `{"challenge":"00000000000000000000000000000000"}`, c, 401)
}
func TestBluetoothPairing(t *testing.T) {
	b := testBridge(t)
	b.connected = false
	challenge := func() (*http.Cookie, string) {
		w := api(t, b, "challenge", "{}", nil, 200)
		var reply struct{ Nonce string }
		json.Unmarshal(w.Body.Bytes(), &reply)
		raw, err := hex.DecodeString(reply.Nonce)
		if err != nil || len(raw) != 16 {
			t.Fatal("bad nonce")
		}
		proof := b.access.mac("PAIR", raw, []byte("002"))[:16]
		return w.Result().Cookies()[0], fmt.Sprintf(`{"mode":"ble","code":"002","proof":"%x"}`, proof)
	}
	c, body := challenge()
	api(t, b, "pair", body, nil, 409)
	api(t, b, "pair", strings.Replace(body, "002", "001", 1), c, 409)
	api(t, b, "pair", body, c, 409)
	c, body = challenge()
	w := api(t, b, "pair", body, c, 200)
	api(t, b, "pair", body, c, 409)
	for _, session := range w.Result().Cookies() {
		if session.Name == sessionName {
			api(t, b, "wifi", `{"challenge":"0123456789abcdef01234567"}`, session, 200)
			b.access.prune(time.Now().Add(sessionLife))
			api(t, b, "state", "", session, 401)
			return
		}
	}
	t.Fatal("no session")
}
func TestCrossOrigin(t *testing.T) {
	b := testBridge(t)
	for _, origin := range []string{"", "https://elsewhere.test"} {
		r := httptest.NewRequest("POST", "https://local.test/agitator/api/challenge", strings.NewReader("{}"))
		r.Header.Set("Content-Type", "application/json")
		if origin != "" {
			r.Header.Set("Origin", origin)
			r.Header.Set("X-Agitator-Request", "panel")
		}
		w := httptest.NewRecorder()
		http.NewCrossOriginProtection().Handler(http.StripPrefix("/agitator", b)).ServeHTTP(w, r)
		if w.Code != 403 {
			t.Fatal("foreign or headerless request accepted")
		}
	}
}
