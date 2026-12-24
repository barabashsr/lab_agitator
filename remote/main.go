// The web API and a single-device broker share an in-memory state cache.
// Both listeners are loopback-only behind the existing HTTPS reverse proxy.
package main

import (
	"bytes"
	"crypto/sha256"
	"crypto/subtle"
	"embed"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"log"
	"net/http"
	"os"
	"regexp"
	"strings"
	"sync"
	"time"

	mqtt "github.com/mochi-mqtt/server/v2"
	"github.com/mochi-mqtt/server/v2/listeners"
	"github.com/mochi-mqtt/server/v2/packets"
)

const device = "agitator-01"
const prefix = "lab/v1/agitator/" + device + "/"

//go:embed web/*
var assets embed.FS
var bootID = regexp.MustCompile("^[0-9a-f]{16}$")

type Snapshot struct {
	V           int    `json:"v"`
	Device      string `json:"device"`
	Boot        string `json:"boot"`
	Seq         uint32 `json:"seq"`
	Revision    uint32 `json:"revision"`
	Uptime      int64  `json:"uptime_ms"`
	Time        int64  `json:"ts_ms"`
	OLED        bool   `json:"oled_ok"`
	Reveal      bool   `json:"reveal"`
	State       string `json:"state"`
	RPM         int    `json:"rpm_tenths"`
	Seconds     int    `json:"duration_s"`
	Ack         uint32 `json:"ack"`
	Heartbeat   int    `json:"hb"`
	RSSI        int    `json:"rssi"`
	WifiDrops   uint32 `json:"wifi_drops"`
	WifiReason  int    `json:"wifi_reason"`
	Reset       int    `json:"reset"`
	Connections uint32 `json:"mqtt_connections"`
	Failed      uint32 `json:"publish_errors"`
	Confirmed   uint32 `json:"confirmed"`
}
type Request struct {
	Boot     string `json:"boot"`
	Revision uint32 `json:"revision"`
	Action   string `json:"action"`
	RPM      *int   `json:"rpm"`
	Seconds  *int   `json:"seconds"`
	Slot     int    `json:"slot"`
}
type Bridge struct {
	mqtt.HookBase
	mu           sync.Mutex
	key          []byte
	access       *Access
	state        Snapshot
	data         json.RawMessage
	seen, issued time.Time
	connected    bool
	pending      uint32
	publish      func([]byte) error
}

func (b *Bridge) ID() string { return "agitator" }
func (b *Bridge) Provides(k byte) bool {
	switch k {
	case mqtt.OnConnectAuthenticate, mqtt.OnACLCheck, mqtt.OnDisconnect, mqtt.OnPublished:
		return true
	}
	return false
}
func matches(credential, hash []byte) bool {
	d := sha256.Sum256(credential)
	return len(credential) == 64 && subtle.ConstantTimeCompare(d[:], hash) == 1
}
func (b *Bridge) OnConnectAuthenticate(c *mqtt.Client, p packets.Packet) bool {
	return c.ID == device && string(p.Connect.Username) == device && matches(p.Connect.Password, b.key) &&
		p.Connect.Clean && (p.Connect.WillTopic == "" || (p.Connect.WillTopic == prefix+"availability" && string(p.Connect.WillPayload) == "offline"))
}
func (b *Bridge) OnACLCheck(c *mqtt.Client, topic string, write bool) bool {
	if c.ID != device {
		return false
	}
	if write {
		return topic == prefix+"state" || topic == prefix+"availability" || topic == prefix+"pair"
	}
	return topic == prefix+"command"
}
func (b *Bridge) OnDisconnect(c *mqtt.Client, _ error, _ bool) {
	if c.ID == device {
		b.mu.Lock()
		if !b.seen.IsZero() {
			log.Printf("mqtt disconnected last_seq=%d last_age_ms=%d rssi=%d", b.state.Seq, time.Since(b.seen).Milliseconds(), b.state.RSSI)
		}
		b.connected = false
		if b.access != nil {
			b.access.clearCode()
		}
		b.mu.Unlock()
	}
}
func (b *Bridge) OnPublished(c *mqtt.Client, p packets.Packet) {
	if c.ID != device {
		return
	}
	b.mu.Lock()
	defer b.mu.Unlock()
	if p.TopicName == prefix+"availability" && string(p.Payload) == "offline" {
		b.connected = false
		if b.access != nil {
			b.access.clearCode()
		}
		return
	}
	if p.TopicName == prefix+"pair" && !p.FixedHeader.Retain && p.FixedHeader.Qos == 0 && !p.FixedHeader.Dup && b.access != nil {
		b.receiveCode(string(p.Payload), time.Now())
		return
	}
	if p.TopicName != prefix+"state" || p.FixedHeader.Retain {
		return
	}
	var s Snapshot
	if json.Unmarshal(p.Payload, &s) != nil || s.V != 1 || s.Device != device || !bootID.MatchString(s.Boot) ||
		s.Seq == 0 || s.Uptime < 0 || (s.State != "playing" && s.State != "paused" && s.State != "stopped" && s.State != "slowing") ||
		(s.Boot == b.state.Boot && s.Seq <= b.state.Seq) {
		return
	}
	if s.Boot != b.state.Boot || s.Ack >= b.pending {
		b.pending = 0
	}
	if b.access != nil && (s.Boot != b.state.Boot || s.State != "stopped" || !s.OLED) {
		b.access.clearCode()
	}
	now := time.Now()
	before := b.linkState(now)
	last := b.state
	gap := now.Sub(b.seen).Milliseconds()
	if b.seen.IsZero() {
		gap = 0
	}
	b.data = append(b.data[:0], p.Payload...)
	b.state = s
	b.seen = now
	b.connected = true
	after := b.linkState(now)
	if before != after || last.Boot != s.Boot || last.Connections != s.Connections ||
		last.WifiDrops != s.WifiDrops || last.Failed != s.Failed || s.Seq != last.Seq+1 {
		log.Printf("telemetry %s->%s gap_ms=%d previous=%d seq=%d boot_changed=%t uptime_ms=%d lag_ms=%d rssi=%d wifi_drops=%d wifi_reason=%d reset=%d mqtt_connections=%d publish_errors=%d confirmed=%d",
			before, after, gap, last.Seq, s.Seq, last.Boot != "" && last.Boot != s.Boot, s.Uptime, now.UnixMilli()-s.Time, s.RSSI, s.WifiDrops, s.WifiReason, s.Reset, s.Connections, s.Failed, s.Confirmed)
	}
	// No command slot, replay or acknowledgement number is consumed here.
	if s.Heartbeat == 1 && after == "live" {
		if err := b.publish([]byte(fmt.Sprintf("seen %s %d %d", s.Boot, s.Seq, s.Uptime))); err != nil {
			log.Printf("receipt publish failed seq=%d", s.Seq)
		}
	}
}
func (b *Bridge) linkState(now time.Time) string {
	switch {
	case b.seen.IsZero():
		return "waiting"
	case !b.connected:
		return "disconnected"
	case now.Sub(b.seen) >= 4*time.Second:
		return "stale"
	case now.Sub(time.UnixMilli(b.state.Time)).Abs() >= 4*time.Second:
		return "clock"
	default:
		return "live"
	}
}
func (b *Bridge) live(now time.Time) bool {
	return b.linkState(now) == "live"
}
func (b *Bridge) command(req Request, now time.Time) (uint32, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	s := b.state
	if !b.live(now) || !s.OLED || s.Revision == 0 || req.Boot != s.Boot || req.Revision != s.Revision {
		return 0, fmt.Errorf("Состояние изменилось или связь потеряна. Проверьте показания.")
	}
	if b.pending >= s.Seq || (b.pending > 0 && now.Sub(b.issued) < 5*time.Second && req.Action != "stop") {
		return 0, fmt.Errorf("Ждём подтверждения от мешалки.")
	}
	rpm, sec := s.RPM, s.Seconds
	if s.State == "slowing" && req.Action != "stop" {
		return 0, fmt.Errorf("Дождитесь окончания торможения.")
	}
	switch req.Action {
	case "start", "set":
		if req.RPM == nil || req.Seconds == nil || *req.RPM < -1500 || *req.RPM > 1500 || *req.Seconds < 0 || *req.Seconds > 359999 {
			return 0, fmt.Errorf("Проверьте скорость и время.")
		}
		rpm, sec = *req.RPM, *req.Seconds
		if req.Action == "start" && (rpm == 0 || s.State != "stopped") {
			return 0, fmt.Errorf("Для пуска остановите мешалку и задайте ненулевую скорость.")
		}
	case "load", "save":
		if req.Slot < 1 || req.Slot > 10 {
			return 0, fmt.Errorf("Неверный номер программы.")
		}
	case "pause":
		if s.State != "playing" {
			return 0, fmt.Errorf("Мешалка остановлена.")
		}
	case "resume":
		if s.State != "paused" || rpm == 0 {
			return 0, fmt.Errorf("Продолжить работу можно с паузы при ненулевой скорости.")
		}
	case "stop":
	default:
		return 0, fmt.Errorf("Неизвестная команда.")
	}
	if req.Action != "save" && req.Action != "load" && req.Slot != 0 {
		return 0, fmt.Errorf("Для этой команды программа не нужна.")
	}
	msg := fmt.Sprintf("%s %d %d %d %s %d %d %d", s.Boot, s.Seq, s.Revision, s.Uptime, req.Action, rpm, sec, req.Slot)
	if err := b.publish([]byte(msg)); err != nil {
		return 0, fmt.Errorf("Не удалось отправить команду.")
	}
	b.pending = s.Seq
	b.issued = now
	log.Printf("request %d %s", s.Seq, req.Action)
	return s.Seq, nil
}
func (b *Bridge) api(w http.ResponseWriter, r *http.Request) {
	if r.Method == "POST" && (r.Header.Get("Content-Type") != "application/json" || r.Header.Get("X-Agitator-Request") != "panel") {
		http.Error(w, "Недопустимый запрос.", 403)
		return
	}
	// Do not hold the broker lock while waiting for a client to upload a body.
	if r.Method == "POST" {
		data, err := io.ReadAll(http.MaxBytesReader(w, r.Body, 512))
		if err != nil {
			http.Error(w, "Недопустимый запрос.", 400)
			return
		}
		r.Body = io.NopCloser(bytes.NewReader(data))
	}
	w.Header().Set("Content-Type", "application/json")
	if b.accessAPI(w, r) {
		return
	}
	switch {
	case r.Method == "GET" && r.URL.Path == "/api/state":
		b.mu.Lock()
		defer b.mu.Unlock()
		state := b.linkState(time.Now())
		json.NewEncoder(w).Encode(map[string]any{"live": state == "live", "connection": state, "sample": b.data, "received": b.seen.UnixMilli()})
	case r.Method == "POST" && r.URL.Path == "/api/command":
		var req Request
		if !readJSON(w, r, &req) {
			return
		}
		seq, err := b.command(req, time.Now())
		if err != nil {
			http.Error(w, err.Error(), 409)
			return
		}
		w.WriteHeader(http.StatusAccepted)
		json.NewEncoder(w).Encode(map[string]any{"seq": seq})
	default:
		http.NotFound(w, r)
	}
}
func (b *Bridge) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	w.Header().Set("Content-Security-Policy", "default-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'; object-src 'none'")
	w.Header().Set("Referrer-Policy", "no-referrer")
	w.Header().Set("X-Content-Type-Options", "nosniff")
	w.Header().Set("Cache-Control", "no-store")
	if strings.HasPrefix(r.URL.Path, "/api/") {
		b.api(w, r)
		return
	}
	name := r.URL.Path
	if name == "/" {
		name = "/index.html"
	}
	mime, ok := map[string]string{
		"/index.html": "text/html; charset=utf-8", "/app.js": "text/javascript", "/style.css": "text/css",
		"/manifest.webmanifest": "application/manifest+json", "/sw.js": "text/javascript",
		"/icon-192.png": "image/png", "/icon-512.png": "image/png", "/maskable-512.png": "image/png",
	}[name]
	if !ok || (r.Method != "GET" && r.Method != "HEAD") {
		http.NotFound(w, r)
		return
	}
	data, err := assets.ReadFile("web" + name)
	if err != nil {
		http.NotFound(w, r)
		return
	}
	w.Header().Set("Content-Type", mime)
	w.Write(data)
}
func readHash(path string) []byte {
	data, err := os.ReadFile(path)
	if err != nil {
		log.Fatal(err)
	}
	hash, err := hex.DecodeString(strings.TrimSpace(string(data)))
	if err != nil || len(hash) != 32 {
		log.Fatal("invalid credential file")
	}
	return hash
}
func main() {
	dir := os.Getenv("AGITATOR_DATA")
	if dir == "" {
		dir = "/data"
	}
	access, err := loadAccess(readHash("pairing.hex"), dir)
	if err != nil {
		log.Fatal(err)
	}
	b := &Bridge{key: readHash("device.sha256"), access: access}
	caps := mqtt.NewDefaultServerCapabilities()
	caps.MaximumClients = 8
	caps.MaximumPacketSize = 2048
	caps.MaximumQos = 1
	caps.MaximumSessionExpiryInterval = 0
	server := mqtt.New(&mqtt.Options{InlineClient: true, Capabilities: caps})
	b.publish = func(data []byte) error { return server.Publish(prefix+"command", data, false, 0) }
	if err := server.AddHook(b, nil); err != nil {
		log.Fatal(err)
	}
	if err := server.AddListener(listeners.NewWebsocket(listeners.Config{ID: "esp", Address: "127.0.0.1:18441"})); err != nil {
		log.Fatal(err)
	}
	if err := server.Serve(); err != nil {
		log.Fatal(err)
	}
	httpServer := http.Server{Addr: "127.0.0.1:18440", Handler: http.NewCrossOriginProtection().Handler(http.StripPrefix("/agitator", b)), ReadTimeout: 5 * time.Second, WriteTimeout: 5 * time.Second, IdleTimeout: 30 * time.Second, MaxHeaderBytes: 8192}
	log.Fatal(httpServer.ListenAndServe())
}
