package main

import (
	"bytes"
	"encoding/binary"
	"fmt"
	"log"
	"math"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"time"

	sherpa "github.com/k2-fsa/sherpa-onnx-go/sherpa_onnx"
)

// voice turns Carl's lines into speech on the processor, offline, because his mind fills the graphics card.
type voice struct {
	tts   *sherpa.OfflineTts
	lines chan string
}

// newVoice loads the voice that `make voice` puts in Voice/ beside Binaries/. Without it Carl only writes.
func newVoice() *voice {
	self, _ := os.Executable()
	folder := filepath.Join(filepath.Dir(self), "..", "Voice")
	models, _ := filepath.Glob(filepath.Join(folder, "*.onnx"))
	if len(models) == 0 {
		log.Printf("Carl has no voice: nothing in %s. Run make voice.", folder)
		return nil
	}
	var c sherpa.OfflineTtsConfig
	// Low noise keeps the pitch and the rhythm even, like an android who picks each word.
	c.Model.Vits = sherpa.OfflineTtsVitsModelConfig{Model: models[0], Tokens: filepath.Join(folder, "tokens.txt"), DataDir: filepath.Join(folder, "espeak-ng-data"), NoiseScale: 0.25, NoiseScaleW: 0.2, LengthScale: 1.04}
	c.Model.NumThreads = 4
	tts := sherpa.NewOfflineTts(&c)
	if tts == nil {
		log.Print("Carl's voice did not load")
		return nil
	}
	v := &voice{tts: tts, lines: make(chan string, 8)}
	go func() {
		for line := range v.lines {
			if err := v.speak(line); err != nil {
				log.Printf("Could not speak: %v", err)
			}
		}
	}()
	return v
}

// say queues a line, so the next move never waits for it.
func (v *voice) say(line string) {
	if v == nil || strings.TrimSpace(line) == "" {
		return
	}
	select {
	case v.lines <- line:
	default:
	}
}

func (v *voice) speak(line string) error {
	start := time.Now()
	sound := v.tts.Generate(strings.NewReplacer("—", ", ", " – ", ", ", "*", "", "…", ".").Replace(line), 0, 1)
	if sound == nil || len(sound.Samples) == 0 {
		return fmt.Errorf("no sound for %q", line)
	}
	var pcm bytes.Buffer
	for _, s := range sound.Samples {
		binary.Write(&pcm, binary.LittleEndian, int16(32000*math.Tanh(2*float64(s))))
	}
	log.Printf("Voiced %.1f s in %.2f s", float64(len(sound.Samples))/float64(sound.SampleRate), time.Since(start).Seconds())
	client := http.Client{Timeout: 3 * time.Second}
	reply, err := client.Post(fmt.Sprintf("%s/voice?rate=%d", game, sound.SampleRate), "application/octet-stream", &pcm)
	if err != nil {
		return err
	}
	defer reply.Body.Close()
	if reply.StatusCode != http.StatusOK {
		return fmt.Errorf("the game answered %s", reply.Status)
	}
	return nil
}

// plain spells contractions out, which his way of speaking never uses.
var plain = func() *strings.Replacer {
	var pairs []string
	for _, p := range [][2]string{{"can't", "cannot"}, {"won't", "will not"}, {"let's", "let us"}, {"I'm", "I am"}, {"it's", "it is"}, {"that's", "that is"}, {"there's", "there is"}, {"here's", "here is"}, {"what's", "what is"}, {"where's", "where is"}, {"he's", "he is"}, {"she's", "she is"}, {"n't", " not"}, {"'re", " are"}, {"'ve", " have"}, {"'ll", " will"}} {
		pairs = append(pairs, p[0], p[1])
		if up := strings.ToUpper(p[0][:1]) + p[0][1:]; up != p[0] && p[0][0] != '\'' && p[0] != "n't" {
			pairs = append(pairs, up, strings.ToUpper(p[1][:1])+p[1][1:])
		}
	}
	return strings.NewReplacer(pairs...)
}()

func spellOut(line string) string {
	return plain.Replace(strings.ReplaceAll(line, "’", "'"))
}
