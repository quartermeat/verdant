package main

import (
	"context"
	"errors"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func say(p *profile, line string) string { return p.memoryReply(line, "", 0) }

func load(t *testing.T, path string) *profile {
	t.Helper()
	p, err := loadProfile(path)
	if err != nil {
		t.Fatal(err)
	}
	return p
}

func TestProfileRoundTrip(t *testing.T) {
	dir := t.TempDir()
	path := filepath.Join(dir, "one", "memory.json")
	p := load(t, path)
	s := state{Session: "a", Pack: map[string]int{"Water": 900}, Completed: []string{"bell"},
		Chat: []chatLine{{1, "Friend", "I plan to drain the gold pool."}}}
	if end, err := p.observe(s); err != nil || end || len(p.Facts) != 0 {
		t.Fatal("invented history", p, err)
	}
	s.Observations = []fact{{1, "friend", "Warden", "red pool", "drained", false}, {2, "carl", "Warden", "blue pool", "drained", false}, {3, "pair", "Warden", "gold pool", "drained", false}}
	if _, err := p.observe(s); err != nil {
		t.Fatal(err)
	}
	p = load(t, path)
	result := say(p, "Carl, who drained which pool?")
	for _, want := range []string{"You drained the red", "I drained the blue", "We drained the gold"} {
		if !strings.Contains(result, want) {
			t.Fatal(result)
		}
	}
	for _, w := range []string{"I drained the blue pool?", "Do not forget the red pool.", "You should drain the gold pool.", "I will drain the blue pool."} {
		say(p, w)
	}
	if got := say(p, "How did we beat him?"); got != result {
		t.Fatal(got)
	}
	say(p, "Carl, correction, I drained the blue pool.")
	say(p, "Forget the red pool.")
	data, err := os.ReadFile(path)
	if err != nil {
		t.Fatal(err)
	}
	for _, wantAbsent := range []string{"red pool", "Water", "plan", "bell"} {
		if strings.Contains(string(data), wantAbsent) {
			t.Fatal(string(data))
		}
	}
	// Export by copying the single profile file, without any world data.
	copyPath := filepath.Join(dir, "two.json")
	if err := os.WriteFile(copyPath, data, 0600); err != nil {
		t.Fatal(err)
	}
	p = load(t, copyPath)
	if _, err := p.observe(s); err != nil {
		t.Fatal(err)
	}
	result = say(p, "What do you remember?")
	if len(p.Facts) != 2 || !p.Facts[0].Corrected || !strings.Contains(result, "You drained the blue") || strings.Contains(result, "red pool") {
		t.Fatal(result)
	}
	s.Session = "b"
	s.Observations = []fact{{1, "pair", "stonehenge", "complete", "completed", false}}
	if end, err := p.observe(s); err != nil || !end || !strings.Contains(p.finale(), "gold pool") {
		t.Fatal(end, err, p.finale())
	}
	if end, err := load(t, copyPath).observe(s); err != nil || end {
		t.Fatal("repeated finale")
	}
}

func TestAlternateProfiles(t *testing.T) {
	t.Setenv("VERDANT_MEMORY", "")
	t.Setenv("VERDANT_PORT", "")
	if memoryPath(state{Alternate: true}) != "" {
		t.Fatal("test must not use live profile")
	}
	t.Setenv("VERDANT_PORT", "9090")
	if memoryPath(state{}) != "" {
		t.Fatal("alternate port must not use live profile")
	}
	path := filepath.Join(t.TempDir(), "broken.json")
	t.Setenv("VERDANT_MEMORY", path)
	if memoryPath(state{Alternate: true}) != path {
		t.Fatal("override ignored")
	}
	for _, bad := range []string{"{", "null", `{"version":99}`} {
		if err := os.WriteFile(path, []byte(bad), 0600); err != nil {
			t.Fatal(err)
		}
		p, err := loadProfile(path)
		if err == nil || p != nil {
			t.Fatal("bad profile accepted")
		}
		if _, err := p.observe(state{Session: "new"}); err != nil {
			t.Fatal(err)
		}
		if data, _ := os.ReadFile(path); string(data) != bad {
			t.Fatal("overwrote bad file")
		}
	}
}

func TestDirectCommands(t *testing.T) {
	p := load(t, "")
	for line, want := range map[string]string{"Wait!": "wait", "Carl, stop.": "wait", "Come back": "friend", "Let's switch.": "ride", "Carl lift me": "lift", "What do you remember?": "reply"} {
		s := state{Hall: []byte(`{"name":"bell"}`), Chat: []chatLine{{1, "Friend", line}}}
		if action := p.direct(s, s.unanswered(0))["action"]; action != want {
			t.Fatalf("%q gave %v", line, action)
		}
		s.Chat = append(s.Chat, chatLine{2, "Carl", "OK"})
		if s.unanswered(0) != 0 {
			t.Fatal("replied to the same message on restart")
		}
	}
}

func TestForgetRetry(t *testing.T) {
	p := load(t, filepath.Join(t.TempDir(), "profile.json"))
	p.Facts = []fact{{Action: "red pool", Result: "drained"}, {Action: "blue pool", Result: "drained"}}
	p.memoryReply("Forget the last memory.", "session", 4)
	p = load(t, p.path)
	p.memoryReply("Forget the last memory.", "session", 4)
	if len(p.Facts) != 1 || p.Facts[0].Action != "red pool" {
		t.Fatal(p.Facts)
	}
}

// Stub both HTTP peers in process. No listeners, model or GPU.
type roundTrip func(*http.Request) (*http.Response, error)

func (r roundTrip) RoundTrip(req *http.Request) (*http.Response, error) { return r(req) }

func TestInterruptSlowModel(t *testing.T) {
	t.Setenv("HOME", t.TempDir())
	previous := client
	defer func() { client = previous }()
	client = &http.Client{Timeout: 3 * time.Second, Transport: roundTrip(func(req *http.Request) (*http.Response, error) {
		var body string
		switch req.URL.Path {
		case "/api/ps":
			body = `{"models":[{"name":"local","context_length":8192}]}`
		case "/api/chat":
			<-req.Context().Done()
			return nil, req.Context().Err()
		case "/state":
			body = `{"session":"a","request_id":9}`
		default:
			return nil, errors.New("unexpected endpoint")
		}
		return &http.Response{StatusCode: 200, Body: io.NopCloser(strings.NewReader(body))}, nil
	})}
	if _, err := choose(state{Session: "a", RequestID: 8}, nil, true, "", ""); !errors.Is(err, context.Canceled) {
		t.Fatal(err)
	}
}

func TestModelURL(t *testing.T) {
	for port, want := range map[string]string{
		"": "http://127.0.0.1:11439", "65535": "http://127.0.0.1:65535", "001": "http://127.0.0.1:1",
		"0": "", "65536": "", "-1": "", "+1": "", "1@elsewhere": "", " 8": "", "9/path": "",
	} {
		if got := modelURL(port); got != want {
			t.Errorf("modelURL(%q) got %q, want %q", port, got, want)
		}
	}
}
