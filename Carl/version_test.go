package main

import (
	"encoding/base64"
	"testing"
)

func TestVersionJSON(t *testing.T) {
	const info = `{"version":"0.17.0","commit":"0123456789abcdef0123456789abcdef01234567","dirty":false}`
	stamp := func(data string) string {
		return "VERDANT_BUILD_INFO_B64:" + base64.StdEncoding.EncodeToString([]byte(data)) + ":END"
	}
	if got, err := versionJSON(stamp(info)); err != nil || got != info {
		t.Fatalf("release got %q, %v", got, err)
	}
	if got, err := versionJSON(""); err != nil || got != `{"version":"development"}` {
		t.Fatalf("development got %q, %v", got, err)
	}
	for _, bad := range []string{stamp(""), "VERDANT_BUILD_INFO_B64:?:END", stamp("null"), stamp("{"), stamp(info + "\n"), "bad" + stamp(info), stamp(info) + "bad"} {
		if _, err := versionJSON(bad); err == nil {
			t.Errorf("accepted %q", bad)
		}
	}
}
