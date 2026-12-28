package main

import "testing"

func TestSpellOut(t *testing.T) {
	for in, want := range map[string]string{
		"I'm here. It’s deep, and we can't jump.":  "I am here. It is deep, and we cannot jump.",
		"Let's go! You don't need it, they'll see": "Let us go! You do not need it, they will see",
		"The Warden's heart":                       "The Warden's heart",
		"She's near where he's standing":           "She is near where he is standing",
	} {
		if got := spellOut(in); got != want {
			t.Errorf("%q became %q, want %q", in, got, want)
		}
	}
}
