package main

import (
	"crypto/sha256"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
	"time"

	mqtt "github.com/mochi-mqtt/server/v2"
	"github.com/mochi-mqtt/server/v2/packets"
)

func TestReturnHeartbeat(t *testing.T) {
	b := testBridge(t)
	client := &mqtt.Client{ID: device}
	now := time.Now()
	var receipts []string
	b.publish = func(body []byte) error { receipts = append(receipts, string(body)); return nil }
	s := Snapshot{Device: device, V: 1, Boot: "0000000000000012", Seq: 10, Revision: 2, Uptime: 2000, Time: now.UnixMilli(), State: "stopped", OLED: true, Heartbeat: 1}
	sample := func() {
		data, err := json.Marshal(s)
		if err != nil {
			t.Fatal(err)
		}
		b.OnPublished(client, packets.Packet{TopicName: prefix + "state", Payload: data})
	}
	sample()
	sample()
	if len(receipts) != 1 || receipts[0] != "seen 0000000000000012 10 2000" || b.pending != 0 {
		t.Fatal("bad receipt", receipts)
	}
	// Set receipt and device time equal to isolate the exact four-second boundary.
	b.seen = time.UnixMilli(s.Time)
	if b.linkState(b.seen.Add(3999*time.Millisecond)) != "live" || b.linkState(b.seen.Add(4*time.Second)) != "stale" {
		t.Fatal("bad freshness window")
	}
	s.Seq++
	s.Time -= 5000
	sample()
	if b.linkState(time.Now()) != "clock" || len(receipts) != 1 {
		t.Fatal("old sample confirmed")
	}
	s.Seq++
	s.Heartbeat = 0
	s.Time = time.Now().UnixMilli()
	sample()
	if !b.live(time.Now()) || len(receipts) != 1 {
		t.Fatal("legacy compatibility")
	}
	b.OnDisconnect(client, nil, false)
	if b.linkState(time.Now()) != "disconnected" {
		t.Fatal("disconnect")
	}
}

func TestPanel(t *testing.T) {
	key := strings.Repeat("a", 64)
	hash := sha256.Sum256([]byte(key))
	a, err := loadAccess(hash[:], t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	a.sessions[a.digest(key)] = Browser{Since: time.Now()}
	b := &Bridge{access: a}
	now := time.Now()
	b.state = Snapshot{Boot: "0123456789abcdef", Revision: 9, Seq: 17, OLED: true, Uptime: 8000, Time: now.UnixMilli(), State: "stopped"}
	b.seen = now
	b.connected = true
	var sent string
	b.publish = func(p []byte) error { sent = string(p); return nil }
	call := func(secret, body string) int {
		r := httptest.NewRequest("POST", "/api/command", strings.NewReader(body))
		r.AddCookie(&http.Cookie{Name: sessionName, Value: secret})
		r.Header.Set("X-Agitator-Request", "panel")
		r.Header.Set("Content-Type", "application/json")
		w := httptest.NewRecorder()
		b.ServeHTTP(w, r)
		return w.Code
	}
	body := `{"action":"start","rpm":-3,"seconds":10,"revision":9,"boot":"0123456789abcdef"}`
	if call("bad", body) != 401 || call(key, strings.Replace(body, "-3", "1501", 1)) != 409 || call(key, strings.Replace(body, "-3", "0", 1)) != 409 || call(key, strings.Replace(body, "9,", "8,", 1)) != 409 || sent != "" {
		t.Fatal("unsafe request accepted")
	}
	if call(key, body) != 202 || sent != "0123456789abcdef 17 9 8000 start -3 10 0" || call(key, body) != 409 {
		t.Fatal("unexpected command or duplicate")
	}
	b.pending = 0
	for _, rpm := range []string{"-1500", "1500"} {
		if call(key, strings.Replace(body, "-3", rpm, 1)) != 202 {
			t.Fatal("valid speed rejected", rpm)
		}
		b.pending = 0
	}
	b.state.State = "slowing"
	if call(key, strings.Replace(body, "start", "set", 1)) != 409 || call(key, strings.Replace(body, "start", "stop", 1)) != 202 {
		t.Fatal("only stop is available during braking")
	}
	b.pending = 0
	b.state.State = "stopped"
	b.seen = now.Add(-6 * time.Second)
	if call(key, body) != 409 {
		t.Fatal("stale command accepted")
	}
}
func TestIdentity(t *testing.T) {
	secret := strings.Repeat("b", 64)
	hash := sha256.Sum256([]byte(secret))
	b := &Bridge{key: hash[:]}
	c := &mqtt.Client{ID: device}
	var pk packets.Packet
	pk.Connect.Clean = true
	pk.Connect.Username = []byte(device)
	if b.OnConnectAuthenticate(c, pk) {
		t.Fatal("missing key accepted")
	}
	pk.Connect.Password = []byte(secret)
	if !b.OnConnectAuthenticate(c, pk) {
		t.Fatal("valid client refused")
	}
	pk.Connect.WillTopic = prefix + "command"
	if b.OnConnectAuthenticate(c, pk) {
		t.Fatal("command will accepted")
	}
	if b.OnACLCheck(c, prefix+"command", true) || b.OnACLCheck(c, "#", false) || !b.OnACLCheck(c, prefix+"command", false) {
		t.Fatal("bad permissions")
	}
}
