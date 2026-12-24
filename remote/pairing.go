package main

import (
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"regexp"
	"strings"
	"time"
)

const sessionName = "agitator_session"
const claimName = "agitator_claim"
const codeLife = 2 * time.Minute
const sessionLife = 180 * 24 * time.Hour

var threeDigits = regexp.MustCompile("^[0-9]{3}$")

type Browser struct {
	ID      string    `json:"id"`
	Label   string    `json:"label"`
	Since   time.Time `json:"since"`
	Current bool      `json:"current,omitempty"`
}
type challenge struct {
	nonce []byte
	until time.Time
}
type budget struct {
	count int
	until time.Time
}

// Access and the current MQTT snapshot share Bridge.mu. Only session digests
// and non-secret display metadata survive a restart.
type Access struct {
	secret          []byte
	file            string
	sessions        map[string]Browser
	claims          map[string]challenge
	limits          map[string]budget
	code            string
	until           time.Time
	viewer, request string
	requests        budget
	misses          int
}

func (a *Access) clearCode() {
	a.code, a.viewer, a.request = "", "", ""
	a.until = time.Time{}
}

func (b *Bridge) receiveCode(payload string, now time.Time) {
	a := b.access
	if !b.live(now) || b.state.State != "stopped" || !b.state.OLED {
		a.clearCode()
		return
	}
	if id, digits, tagged := strings.Cut(payload, " "); tagged {
		// Only the matching outstanding browser can use an automatic reveal.
		if id == "" || id != a.request || !now.Before(a.until) {
			return
		}
		if digits == "can" {
			a.clearCode()
			return
		}
		if a.code == "" && threeDigits.MatchString(digits) {
			a.code = digits
			// Leave time for the request and response on the wire.
			a.until = now.Add(codeLife - 5*time.Second)
		}
		return
	}
	// A physical PRESETS hold works independently of browser requests.
	a.clearCode()
	if threeDigits.MatchString(payload) {
		a.code = payload
		a.until = now.Add(codeLife)
	}
}

func (b *Bridge) requestCode(w http.ResponseWriter, claim string, now time.Time) {
	a, s := b.access, b.state
	if !b.live(now) || !s.OLED || s.State != "stopped" || !s.Reveal || s.Seq == 0 || s.Revision == 0 || b.pending != 0 {
		http.Error(w, "Остановите мешалку, выйдите из меню и проверьте связь с сервером.", 409)
		return
	}
	if a.request != "" {
		if claim == a.viewer {
			json.NewEncoder(w).Encode(map[string]bool{"requested": true})
			return
		}
		http.Error(w, "Код уже запрошен в другом браузере. Нажмите ручку для отмены или дождитесь окончания отсчёта.", 409)
		return
	}
	if a.code != "" {
		json.NewEncoder(w).Encode(map[string]bool{"manual": true})
		return
	}
	if a.misses >= 3 {
		http.Error(w, "После трёх ошибок получите код вручную на мешалке или подключитесь через Bluetooth.", 429)
		return
	}
	if !now.Before(a.requests.until) {
		a.requests = budget{until: now.Add(10 * time.Minute)}
	}
	if a.requests.count >= 3 {
		http.Error(w, "Слишком много запросов. Подождите до десяти минут или получите код вручную.", 429)
		return
	}
	msg := fmt.Sprintf("%s %d %d %d reveal 0 0 0", s.Boot, s.Seq, s.Revision, s.Uptime)
	if err := b.publish([]byte(msg)); err != nil {
		http.Error(w, "Не удалось запросить код.", 409)
		return
	}
	token := rand.Text()
	a.viewer = a.digest(token)
	a.request = fmt.Sprint(s.Seq)
	a.until = now.Add(6 * time.Second)
	a.requests.count++
	setCookie(w, claimName, token, codeLife)
	json.NewEncoder(w).Encode(map[string]bool{"requested": true})
}

func loadAccess(secret []byte, dir string) (*Access, error) {
	a := &Access{secret: secret, file: filepath.Join(dir, "sessions.json"), sessions: make(map[string]Browser),
		claims: make(map[string]challenge), limits: make(map[string]budget)}
	data, err := os.ReadFile(a.file)
	if os.IsNotExist(err) {
		return a, nil
	}
	if err != nil {
		return nil, err
	}
	if err = json.Unmarshal(data, &a.sessions); err != nil || a.sessions == nil {
		return nil, fmt.Errorf("invalid browser database")
	}
	return a, nil
}
func (a *Access) save() error {
	f, err := os.CreateTemp(filepath.Dir(a.file), ".sessions-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	err = json.NewEncoder(f).Encode(a.sessions)
	if err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	return os.Rename(f.Name(), a.file)
}
func (a *Access) mac(purpose string, data ...[]byte) []byte {
	h := hmac.New(sha256.New, a.secret)
	h.Write([]byte(purpose))
	for _, part := range data {
		h.Write(part)
	}
	return h.Sum(nil)
}
func (a *Access) digest(value string) string {
	return hex.EncodeToString(a.mac("SESSION", []byte(value)))
}
func cookie(r *http.Request, name string) string {
	c, err := r.Cookie(name)
	if err != nil {
		return ""
	}
	return c.Value
}
func setCookie(w http.ResponseWriter, name, value string, life time.Duration) {
	http.SetCookie(w, &http.Cookie{Name: name, Value: value, Path: "/agitator/", MaxAge: int(life / time.Second),
		Secure: true, HttpOnly: true, SameSite: http.SameSiteStrictMode})
}
func (a *Access) prune(now time.Time) {
	for id, s := range a.sessions {
		if !now.Before(s.Since.Add(sessionLife)) {
			delete(a.sessions, id)
		}
	}
	for id, c := range a.claims {
		if !now.Before(c.until) {
			delete(a.claims, id)
		}
	}
	for ip, b := range a.limits {
		if !now.Before(b.until) {
			delete(a.limits, ip)
		}
	}
	if !now.Before(a.until) {
		a.clearCode()
	}
}
func (a *Access) allow(ip string, now time.Time) bool {
	b, known := a.limits[ip]
	if !known {
		if len(a.limits) >= 512 {
			return false
		}
		b.until = now.Add(codeLife)
	}
	if b.count >= 12 {
		return false
	}
	b.count++
	a.limits[ip] = b
	return true
}
func browserLabel(ua string) string {
	for _, s := range []string{"Android", "iPhone", "iPad", "Windows", "Macintosh", "Linux"} {
		if strings.Contains(ua, s) {
			return s
		}
	}
	return "Browser"
}
func readJSON(w http.ResponseWriter, r *http.Request, v any) bool {
	d := json.NewDecoder(http.MaxBytesReader(w, r.Body, 512))
	d.DisallowUnknownFields()
	if d.Decode(v) != nil || d.Decode(&struct{}{}) != io.EOF {
		http.Error(w, "Недопустимый запрос.", 400)
		return false
	}
	return true
}
func (b *Bridge) accessAPI(w http.ResponseWriter, r *http.Request) bool {
	b.mu.Lock()
	defer b.mu.Unlock()
	now := time.Now()
	a := b.access
	a.prune(now)
	me := a.digest(cookie(r, sessionName))
	_, paired := a.sessions[me]
	respond := func(v any) { json.NewEncoder(w).Encode(v) }
	route := r.Method + " " + r.URL.Path
	claim := a.digest(cookie(r, claimName))
	if route == "GET /api/session" {
		respond(map[string]bool{"paired": paired, "online": b.live(now), "reveal": b.state.Reveal,
			"ready": a.viewer == claim && a.code != "" && b.live(now)})
		return true
	}
	if route == "POST /api/challenge" || route == "POST /api/pair" || route == "POST /api/reveal" {
		if paired {
			http.Error(w, "Браузер уже подключён. Обновите страницу.", 409)
			return true
		}
		if !a.allow(r.Header.Get("X-Real-IP"), now) {
			http.Error(w, "Слишком много попыток. Подождите две минуты.", 429)
			return true
		}
		if route == "POST /api/reveal" {
			if readJSON(w, r, &struct{}{}) {
				b.requestCode(w, claim, now)
			}
			return true
		}
		if route == "POST /api/challenge" {
			delete(a.claims, claim)
			if len(a.claims) >= 64 {
				http.Error(w, "Повторите попытку через две минуты.", 429)
				return true
			}
			token := rand.Text()
			nonce := make([]byte, 16)
			rand.Read(nonce)
			a.claims[a.digest(token)] = challenge{nonce, now.Add(codeLife)}
			setCookie(w, claimName, token, codeLife)
			respond(map[string]string{"nonce": hex.EncodeToString(nonce)})
			return true
		}
		var p struct{ Mode, Code, Proof string }
		if !readJSON(w, r, &p) {
			return true
		}
		valid := false
		if threeDigits.MatchString(p.Code) {
			switch p.Mode {
			case "ble":
				c, ok := a.claims[claim]
				delete(a.claims, claim)
				setCookie(w, claimName, "", -time.Second)
				proof, err := hex.DecodeString(p.Proof)
				valid = ok && err == nil && hmac.Equal(proof, a.mac("PAIR", c.nonce, []byte(p.Code))[:16])
			case "online":
				if a.code != "" && (a.viewer == "" || a.viewer == claim) && b.live(now) && b.state.State == "stopped" && b.state.OLED {
					valid = hmac.Equal([]byte(p.Code), []byte(a.code))
					if !valid && a.viewer != "" {
						a.misses++
					}
					// One guess per physical reveal, including incorrect guesses.
					b.publish([]byte("paired " + a.code))
					if a.viewer != "" {
						setCookie(w, claimName, "", -time.Second)
					}
					a.clearCode()
				}
			}
		}
		if !valid {
			http.Error(w, "Код неверный или устарел. Получите новый код на мешалке.", 409)
			return true
		}
		a.misses = 0
		a.requests = budget{}
		if len(a.sessions) >= 128 {
			http.Error(w, "Отключите старый браузер и повторите попытку.", 409)
			return true
		}
		token := rand.Text()
		id := a.digest(token)
		a.sessions[id] = Browser{ID: rand.Text(), Label: browserLabel(r.UserAgent()), Since: now.UTC()}
		if err := a.save(); err != nil {
			delete(a.sessions, id)
			http.Error(w, "Не удалось сохранить браузер.", 503)
			return true
		}
		setCookie(w, sessionName, token, sessionLife)
		respond(map[string]bool{"paired": true})
		return true
	}
	if !paired {
		http.Error(w, "Сначала подключите браузер.", 401)
		return true
	}
	switch route {
	case "GET /api/devices":
		list := make([]Browser, 0, len(a.sessions))
		for k, s := range a.sessions {
			s.Current = k == me
			list = append(list, s)
		}
		respond(list)
	case "POST /api/revoke":
		var req struct{ ID string }
		if !readJSON(w, r, &req) {
			return true
		}
		for k, s := range a.sessions {
			if s.ID != req.ID {
				continue
			}
			delete(a.sessions, k)
			if err := a.save(); err != nil {
				a.sessions[k] = s
				http.Error(w, "Не удалось отключить браузер.", 503)
				return true
			}
			if k == me {
				setCookie(w, sessionName, "", -time.Second)
			}
			break
		}
		respond(map[string]bool{"ok": true})
	case "POST /api/wifi", "POST /api/link":
		var req struct{ Challenge string }
		if !readJSON(w, r, &req) {
			return true
		}
		data, err := hex.DecodeString(req.Challenge)
		purpose, size := "WIFI", 12
		if route == "POST /api/link" {
			purpose, size = "CTRL", 16
		}
		if err != nil || len(data) != size {
			http.Error(w, "Неверный запрос Bluetooth.", 400)
			return true
		}
		respond(map[string]string{"key": hex.EncodeToString(a.mac(purpose, data))})
	default:
		return false
	}
	return true
}
