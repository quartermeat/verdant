package main

import (
	"encoding/base64"
	"encoding/json"
	"errors"
	"strings"
)

// The release builder sets this via -ldflags -X. Both ELF binaries retain
// the delimited string for inspection without loading any shared libraries.
var releaseInfoB64 string

func versionJSON(stamp string) (string, error) {
	if stamp == "" {
		return `{"version":"development"}`, nil
	}
	value, prefix := strings.CutPrefix(stamp, "VERDANT_BUILD_INFO_B64:")
	value, suffix := strings.CutSuffix(value, ":END")
	data, err := base64.StdEncoding.Strict().DecodeString(value)
	if !prefix || !suffix || err != nil || !json.Valid(data) || data[0] != '{' || strings.ContainsAny(string(data), "\r\n") {
		return "", errors.New("invalid embedded build info")
	}
	return string(data), nil
}
