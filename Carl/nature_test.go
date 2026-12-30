package main

import (
	"strings"
	"testing"
)

func TestNatureComesFromTheHospital(t *testing.T) {
	if nature(nil) != "" {
		t.Fatal("without answers Carl stays as he was")
	}
	line := nature([]string{`What did he call you? "Captain"`})
	if !strings.Contains(line, `["What did he call you? \"Captain\""]`) || !strings.Contains(line, "stay honest") {
		t.Fatal(line)
	}
	if strings.Count(nature(strings.Split(strings.Repeat("a,", 40), ",")), `"a"`) != 12 {
		t.Fatal("a long save must not crowd out the game")
	}
}
