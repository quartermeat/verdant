package main

import (
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func workshop(t *testing.T) (*builders, *[]string) {
	var sent []string
	b := &builders{root: t.TempDir()}
	b.start = func(root, id string) error {
		wish, err := os.ReadFile(filepath.Join(root, "Saved/builders", id, "wish.txt"))
		sent = append(sent, string(wish))
		return err
	}
	return b, &sent
}

func said(id int, text string) state {
	return state{Chat: []chatLine{{ID: id, From: "Friend", Text: text}}}
}

func TestOnlyAPlainYesSendsTheWish(t *testing.T) {
	for _, c := range []struct {
		words string
		sent  bool
	}{{"Yes.", true}, {"Yeah, do that!", true}, {"Carl, go ahead.", true}, {"No.", false}, {"Yes, but make it red", false}, {"yes or no?", false}, {"Don't do it", false}, {"What would that cost?", false}, {"You", false}} {
		b, sent := workshop(t)
		if line := b.propose("a stone bridge to the island.", 4); !strings.HasSuffix(line, "a stone bridge to the island. Shall I?") {
			t.Fatal(line)
		}
		if b.answer(said(4, "yes"), 4) != "" {
			t.Fatal("the words that made the wish can't also agree to it")
		}
		b.answer(said(5, c.words), 5)
		if got := len(*sent) == 1; got != c.sent {
			t.Errorf("%q sent=%v", c.words, got)
		}
		if b.answer(said(6, "yes"), 6); len(*sent) > 1 || !c.sent && len(*sent) > 0 {
			t.Errorf("%q: a later yes sent a wish that was gone", c.words)
		}
	}
}

func TestOldYesOneAtATimeAndDailyLimit(t *testing.T) {
	b, sent := workshop(t)
	b.propose("rain", 1)
	b.askedAt = time.Now().Add(-3 * time.Minute)
	if b.answer(said(2, "yes"), 2); len(*sent) != 0 {
		t.Fatal("an old proposal was accepted")
	}
	if err := b.send("rain"); err != nil {
		t.Fatal(err)
	}
	if line := b.propose("snow", 3); !strings.Contains(line, "one at a time") || b.wish != "" {
		t.Fatal(line)
	}
	day := time.Now().Format("20060102")
	os.Remove(filepath.Join(b.folder(), "current.json"))
	for _, n := range []string{"a", "b", "c", "d", "e"} {
		os.MkdirAll(filepath.Join(b.folder(), day+"-"+n), 0700)
	}
	if err := b.send("snow"); err == nil {
		t.Fatal("no daily limit")
	}
}

func TestNewsIsToldOnce(t *testing.T) {
	b, _ := workshop(t)
	b.send("rain")
	if b.news() != "" {
		t.Fatal("told before it was done")
	}
	w, _ := b.status()
	os.WriteFile(filepath.Join(b.folder(), "current.json"), []byte(`{"id":"`+w.ID+`","wish":"rain","stage":"done","note":"It rains now."}`), 0600)
	if b.news() != "The builders are finished. It rains now." || b.news() != "" {
		t.Fatal("not told exactly once")
	}
	var none *builders
	if none.news() != "" || none.answer(said(1, "yes"), 1) != "" || none.sense() != "none here" || none.propose("x", 1) == "" {
		t.Fatal("a game without builders")
	}
}
