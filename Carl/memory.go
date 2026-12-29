package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"log"
	"os"
	"path/filepath"
	"slices"
	"strings"
	"unicode"
)

// Only the body's observations enter this file. Chat, model output, orders,
// inventory and progression stay out, even when a player corrects a role.
type fact struct {
	ID        int    `json:"id"`
	Actor     string `json:"actor"`
	Place     string `json:"place"`
	Action    string `json:"action"`
	Result    string `json:"result"`
	Corrected bool   `json:"corrected,omitempty"`
}

type profile struct {
	Version     int    `json:"version"`
	Session     string `json:"session"`
	Through     int    `json:"through"`
	Facts       []fact `json:"facts"`
	EditSession string `json:"edit_session,omitempty"`
	LastEdit    int    `json:"last_edit,omitempty"`
	path        string
}

func memoryPath(s state) string {
	if path := os.Getenv("VERDANT_MEMORY"); path != "" {
		return path
	}
	if s.Alternate || os.Getenv("VERDANT_PORT") != "" {
		return ""
	}
	return filepath.Join("Saved", "carl-memory.json")
}

func loadProfile(path string) (*profile, error) {
	p := &profile{path: path}
	if path != "" {
		data, err := os.ReadFile(path)
		if err == nil {
			if err := json.Unmarshal(data, p); err != nil {
				return nil, err
			}
			if p.Version != 1 {
				return nil, fmt.Errorf("unsupported profile version %d", p.Version)
			}
			return p, nil
		}
		if !errors.Is(err, os.ErrNotExist) {
			return nil, err
		}
	}
	p.Version = 1
	return p, nil
}

// Write beside the destination so a failed write leaves the old file intact.
func (p *profile) save() error {
	if p.path == "" {
		return nil
	}
	dir := filepath.Dir(p.path)
	if err := os.MkdirAll(dir, 0700); err != nil {
		return err
	}
	f, err := os.CreateTemp(dir, ".carl-*")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	err = json.NewEncoder(f).Encode(p)
	if closeErr := f.Close(); err != nil {
		return err
	} else if closeErr != nil {
		return closeErr
	}
	return os.Rename(f.Name(), p.path)
}

// A cursor survives corrections and deletions, so polling the same state
// or restarting the mind cannot silently put a forgotten event back.
func (p *profile) observe(s state) (bool, error) {
	if p == nil || s.Session == "" {
		return false, nil
	}
	next := *p
	if next.Session != s.Session {
		next.Session = s.Session
		next.Through = 0
	}
	ending := false
	for _, f := range s.Observations {
		if f.ID <= next.Through {
			continue
		}
		next.Through = f.ID
		next.Facts = append(next.Facts, f)
		if f.Place == "stonehenge" && f.Result == "completed" {
			ending = true
		}
	}
	if next.Through == 0 || (next.Session == p.Session && next.Through == p.Through) {
		return false, nil
	}
	next.Facts = next.Facts[max(0, len(next.Facts)-96):]
	if err := next.save(); err != nil {
		return false, err
	}
	*p = next
	return ending, nil
}

func (f fact) describe() string {
	who := map[string]string{"carl": "I", "friend": "You", "pair": "We"}[f.Actor]
	if who == "" {
		return ""
	}
	switch f.Result {
	case "drained":
		return who + " drained the " + f.Action + " in the Warden’s hall."
	case "raised":
		return who + " raised a lintel at Stonehenge."
	case "supported":
		return who + " set a support at Stonehenge."
	case "completed":
		name := map[string]string{"bell": "the Bell Yard", "arch_water": "the water arch", "arch_garden": "the garden arch", "arch_wind": "the wind arch", "stonehenge": "Stonehenge", "warden": "the Warden encounter", "husk": "the Husk encounter", "drift": "the Drift encounter", "cistern": "the Cistern", "sluice": "the Sluice"}[f.Place]
		if name != "" {
			return who + " completed " + name + "."
		}
	}
	return ""
}

func words(line string) string {
	parts := strings.FieldsFunc(strings.ToLower(line), func(r rune) bool { return !unicode.IsLetter(r) })
	return strings.Join(parts, " ")
}

func (p *profile) recall(topic string) string {
	if p == nil {
		return "I could not read our memory file."
	}
	var lines []string
	seen := map[string]bool{}
	for i := len(p.Facts) - 1; i >= 0 && len(lines) < 3; i-- {
		f := p.Facts[i]
		if topic == "Warden" && f.Result != "drained" {
			continue
		}
		if topic != "" && !strings.EqualFold(f.Place, topic) && f.Action != topic {
			continue
		}
		key := f.Place + "/" + f.Action
		if line := f.describe(); line != "" && !seen[key] {
			seen[key] = true
			lines = append(lines, line)
		}
	}
	if len(lines) == 0 {
		return "I have no memory of that yet."
	}
	return strings.Join(lines, " ")
}

func (p *profile) finale() string {
	for i := len(p.Facts) - 1; i >= 0; i-- {
		f := p.Facts[i]
		if f.Actor == "pair" && f.Place != "stonehenge" && f.describe() != "" {
			return "The circle is whole. I remember this. " + f.describe()
		}
	}
	return "The circle is whole. We restored Stonehenge."
}

func (p *profile) edit(pool, actor, session string, message int) string {
	if p == nil {
		return "I could not read our memory file."
	}
	next := *p
	if message > 0 && p.EditSession == session && message <= p.LastEdit {
		return "I have already made that change."
	}
	next.EditSession = session
	next.LastEdit = message
	next.Facts = slices.Clone(p.Facts)
	for i := len(next.Facts) - 1; i >= 0; i-- {
		f := &next.Facts[i]
		if pool != "" && f.Action != pool {
			continue
		}
		if actor != "" && f.Result != "drained" {
			continue
		}
		line := "I forgot that memory."
		if actor == "" {
			next.Facts = slices.Delete(next.Facts, i, i+1)
		} else {
			f.Actor = actor
			f.Corrected = true
			line = "Corrected. " + f.describe()
		}
		if err := next.save(); err != nil {
			log.Print(err)
			return "I could not save that change."
		}
		*p = next
		return line
	}
	return "I have no matching memory to change."
}

// Resolve direct memory requests without waiting for inference. Never allow
// a model-generated action, question, negation or plan to edit the file.
func (p *profile) memoryReply(line, session string, message int) string {
	w := strings.TrimSpace(strings.TrimPrefix(words(line), "carl "))
	w = strings.TrimPrefix(w, "please ")
	pool := ""
	for _, color := range []string{"red", "blue", "gold"} {
		if strings.Contains(w, color+" pool") {
			pool = color + " pool"
			break
		}
	}
	if strings.HasPrefix(w, "forget ") {
		target := strings.TrimPrefix(w, "forget ")
		if target == "the last memory" || target == "that memory" || target == "my last memory" {
			return p.edit("", "", session, message)
		}
		if pool != "" && (target == pool || target == "the "+pool || target == "the "+pool+" memory") {
			return p.edit(pool, "", session, message)
		}
		return "Say forget the last memory, or name a pool to forget."
	}
	correction := strings.TrimSpace(strings.TrimPrefix(strings.TrimPrefix(strings.TrimPrefix(w, "correction "), "actually "), "no "))
	if pool != "" && correction != w && !strings.Contains(line, "?") {
		for phrase, actor := range map[string]string{"i": "friend", "you": "carl", "we": "pair", "we both": "pair", "carl": "carl"} {
			if correction == phrase+" drained the "+pool || correction == phrase+" drained "+pool {
				return p.edit(pool, actor, session, message)
			}
		}
	}
	if strings.HasPrefix(w, "correct ") || strings.HasPrefix(w, "correction ") {
		return "Tell me who drained which pool. For example, correction, I drained the red pool."
	}
	if strings.Contains(w, "you remember") || strings.Contains(w, "your memories") || strings.Contains(w, "who drained") || strings.Contains(w, "which pool") || strings.Contains(w, "how did we beat") || strings.Contains(w, "our memories") {
		if pool != "" {
			return p.recall(pool)
		}
		if strings.Contains(w, "pool") || strings.Contains(w, "warden") || strings.Contains(w, "drain") || strings.Contains(w, "beat him") {
			return p.recall("Warden")
		}
		for _, place := range []string{"bell", "stonehenge", "drift", "husk", "cistern", "sluice"} {
			if strings.Contains(w, place) {
				return p.recall(place)
			}
		}
		return p.recall("")
	}
	return ""
}

func (p *profile) direct(s state, message int) map[string]any {
	for _, l := range s.Chat {
		if l.ID != message || l.From != "Friend" {
			continue
		}
		w := strings.TrimSpace(strings.TrimSuffix(strings.TrimPrefix(words(l.Text), "carl "), " carl"))
		w = strings.TrimSuffix(strings.TrimPrefix(w, "please "), " please")
		switch w {
		case "stop", "wait", "stay", "hold on":
			return map[string]any{"action": "wait", "say": "I will wait."}
		case "come back", "come here":
			return map[string]any{"action": "friend", "say": "On my way."}
		}
		var hall struct{ Name, Place string }
		_ = json.Unmarshal(s.Hall, &hall)
		if strings.HasPrefix(hall.Place, "Two Stones") && (w == "stand on the north stone" || w == "stand on the south stone") {
			return map[string]any{"action": "stand", "direction": strings.Fields(w)[3], "say": "I will hold that stone."}
		}
		if hall.Name == "bell" {
			switch w {
			case "let s switch", "lets switch", "switch", "stand on the block", "ride the block", "your turn":
				return map[string]any{"action": "ride", "say": "I will stand on the block."}
			case "lift me", "lift me up", "lift the beam", "show me how to lift":
				return map[string]any{"action": "lift", "say": "I will try to lift it."}
			}
		}
		if line := p.memoryReply(l.Text, s.Session, message); line != "" {
			return map[string]any{"action": "reply", "say": line}
		}
	}
	return nil
}
