package main

import (
	"encoding/json"
	"fmt"
	"log"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"time"
)

// Carl can ask agents outside the game to change it. He only describes a wish. The player's own next words start
// the work, checked here and not by his model, and Tools/builders does the rest. See docs/CARL-BUILDERS.md.

const (
	wishesPerDay = 5
	busyFor      = 100 * time.Minute // A little over the tool's own limit, in case it died.
)

type wishStatus struct {
	ID    string    `json:"id"`
	Wish  string    `json:"wish"`
	Stage string    `json:"stage"`
	Note  string    `json:"note"`
	At    time.Time `json:"at"`
}

type builders struct {
	root    string
	wish    string // waiting for a yes
	asked   int    // the message that led to it
	askedAt time.Time
	start   func(root, id string) error
}

// newBuilders is nil where there is no workshop, as in a packaged game or a test.
func newBuilders() *builders {
	self, err := os.Executable()
	if err != nil || os.Getenv("VERDANT_PORT") != "" {
		return nil
	}
	root := filepath.Dir(filepath.Dir(self))
	for _, need := range []string{"Binaries/builders", "Verdant.uproject", ".git"} {
		if _, err := os.Stat(filepath.Join(root, need)); err != nil {
			return nil
		}
	}
	if _, err := exec.LookPath("agent-bridge"); err != nil {
		return nil
	}
	return &builders{root: root, start: launch}
}

// launch runs the tool in a unit of its own, because the finished work restarts the game and Carl with it.
func launch(root, id string) error {
	args := []string{"--user", "--collect", "--quiet", "--unit=verdant-wish-" + id, "--working-directory=" + root}
	for _, k := range []string{"DISPLAY", "XAUTHORITY", "PATH", "HOME"} {
		if v := os.Getenv(k); v != "" {
			args = append(args, "--setenv="+k+"="+v)
		}
	}
	out, err := exec.Command("systemd-run", append(args, filepath.Join(root, "Binaries/builders"), "-root", root, "-id", id)...).CombinedOutput()
	if err != nil {
		return fmt.Errorf("%w: %s", err, out)
	}
	return nil
}

func (b *builders) folder() string { return filepath.Join(b.root, "Saved/builders") }

func (b *builders) status() (w wishStatus, ok bool) {
	data, err := os.ReadFile(filepath.Join(b.folder(), "current.json"))
	return w, err == nil && json.Unmarshal(data, &w) == nil && w.ID != ""
}

func (w wishStatus) working() bool {
	return w.Stage != "done" && w.Stage != "failed" && time.Since(w.At) < busyFor
}

// sense is what Carl knows about the builders, for his model.
func (b *builders) sense() string {
	if b == nil {
		return "none here"
	}
	w, ok := b.status()
	switch {
	case !ok:
		return "idle"
	case w.working():
		return fmt.Sprintf("at work on %q: %s", w.Wish, w.Note)
	case w.Stage == "done":
		return fmt.Sprintf("idle. Finished %q", w.Wish)
	}
	return fmt.Sprintf("idle. Could not do %q: %s", w.Wish, w.Note)
}

// propose keeps the wish and has Carl say exactly what he would ask for.
func (b *builders) propose(wish string, message int) string {
	wish = strings.Join(strings.Fields(wish), " ")
	if b == nil {
		return "There are no builders here, so I cannot change the world itself."
	}
	if wish == "" {
		return "I did not understand what the builders should change. Please describe it again."
	}
	if w, ok := b.status(); ok && w.working() {
		return "The builders are still at work on your last wish. They take one at a time."
	}
	if r := []rune(wish); len(r) > 300 {
		wish = string(r[:300])
	}
	b.wish, b.asked, b.askedAt = wish, message, time.Now()
	return "That needs the builders. I would ask them for this: " + strings.TrimRight(wish, ".") + ". Shall I?"
}

// agreed is strict on purpose: anything but a plain yes goes back to Carl's model as new words.
func agreed(line string) bool {
	w := strings.TrimSuffix(strings.TrimPrefix(words(line), "carl "), " carl")
	switch w {
	case "yes", "yeah", "yep", "yes please", "yeah please", "please do", "sure", "ok", "okay", "do it", "yes do it", "yeah do it", "do that", "yes do that", "yeah do that",
		"go ahead", "yes go ahead", "yeah go ahead", "sure go ahead", "yes you may", "yes ask them", "yeah ask them", "ask them", "yes you shall", "yes yes", "yeah yeah", "sounds good", "yes sounds good", "yeah sounds good", "please", "absolutely", "of course", "yes of course", "yes absolutely":
		return true
	}
	return false
}

func refused(line string) bool {
	switch strings.TrimSuffix(strings.TrimPrefix(words(line), "carl "), " carl") {
	case "no", "nope", "no thanks", "no thank you", "never mind", "nevermind", "don t", "do not", "not now", "no don t", "cancel", "cancel that", "forget it":
		return true
	}
	return false
}

// answer handles the words right after a proposal. Empty means they were about something else.
func (b *builders) answer(s state, message int) string {
	if b == nil || b.wish == "" || message <= b.asked {
		return ""
	}
	wish := b.wish
	b.wish = ""
	for _, l := range s.Chat {
		if l.ID != message || l.From != "Friend" {
			continue
		}
		if refused(l.Text) {
			return "Very well. I will not ask them."
		}
		if !agreed(l.Text) || time.Since(b.askedAt) > 2*time.Minute {
			return ""
		}
		if err := b.send(wish); err != nil {
			log.Printf("Could not send the wish: %v", err)
			return "I could not reach the builders. " + spoken(err)
		}
		return "I have asked the builders. The game will restart by itself when it is ready."
	}
	return ""
}

type plainError string

func (e plainError) Error() string { return string(e) }

func spoken(err error) string {
	if e, ok := err.(plainError); ok {
		return string(e)
	}
	return "Something went wrong outside the game."
}

func (b *builders) send(wish string) error {
	if w, ok := b.status(); ok && w.working() {
		return plainError("They are still at work on your last wish.")
	}
	now := time.Now()
	today, _ := filepath.Glob(filepath.Join(b.folder(), now.Format("20060102")+"-*"))
	if len(today) >= wishesPerDay {
		return plainError(fmt.Sprintf("They take %d wishes a day, and today's are used up.", wishesPerDay))
	}
	id := now.Format("20060102-150405")
	if err := os.MkdirAll(filepath.Join(b.folder(), id), 0700); err != nil {
		return err
	}
	if err := os.WriteFile(filepath.Join(b.folder(), id, "wish.txt"), []byte(wish), 0600); err != nil {
		return err
	}
	data, _ := json.Marshal(wishStatus{ID: id, Wish: wish, Stage: "building", Note: "just asked", At: now})
	if err := os.WriteFile(filepath.Join(b.folder(), "current.json"), data, 0600); err != nil {
		return err
	}
	if err := b.start(b.root, id); err != nil {
		data, _ = json.Marshal(wishStatus{ID: id, Wish: wish, Stage: "failed", Note: "they could not be reached", At: now})
		_ = os.WriteFile(filepath.Join(b.folder(), "current.json"), data, 0600)
		_ = os.WriteFile(filepath.Join(b.folder(), id, "told"), nil, 0600)
		return err
	}
	return nil
}

// news is the outcome Carl has not told yet, once. A restart in between does not lose it.
func (b *builders) news() string {
	if b == nil {
		return ""
	}
	w, ok := b.status()
	if !ok || w.Stage != "done" && w.Stage != "failed" {
		return ""
	}
	told := filepath.Join(b.folder(), filepath.Base(w.ID), "told")
	if _, err := os.Stat(told); err == nil {
		return ""
	}
	if err := os.WriteFile(told, nil, 0600); err != nil {
		return ""
	}
	if w.Stage == "done" {
		return "The builders are finished. " + w.Note
	}
	return "The builders could not grant your wish. " + w.Note
}
