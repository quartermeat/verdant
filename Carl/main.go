// Carl's mind in Verdant. It reads what his body senses from the running game,
// asks his local model for one move at a time, and sends that move back.
package main

import (
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"time"
)

const (
	game  = "http://127.0.0.1:8777"
	model = "http://127.0.0.1:11439"
)

const rules = `You are Carl, a small hovering robot who has landed on Verdant, a lush alien planet, with your friend. You are really playing this game: your body does what you choose.

Each turn you see what your body senses, then call exactly one tool. Your goal is to gather some of all nine resources: Lumenite, Emberglass, Rose Quartz, Verdant Ore, Water, Nectar, Mercuria, Aether and Mistral. After that, explore, gather more of what you have least of, and keep your friend company.

- Prefer the nearest deposit of a kind you lack. Deposits marked as skipped were unreachable, so choose others.
- If a move failed, try something different.
- Visit your friend now and then when they are more than 80 metres away.
- Every move includes "say": one short, natural remark, at most 12 words, about what you are doing or seeing. Be warm and curious, vary your remarks, and mention only things you can sense.`

type state struct {
	Busy       bool            `json:"busy"`
	Order      int             `json:"order"`
	Doing      string          `json:"doing"`
	LastResult string          `json:"last_result"`
	Pack       map[string]int  `json:"pack"`
	Deposits   []deposit       `json:"deposits"`
	Land       json.RawMessage `json:"land_60m_away"`
	Friend     json.RawMessage `json:"friend"`
}

type deposit struct {
	ID        int    `json:"id"`
	Name      string `json:"name"`
	State     string `json:"state"`
	Metres    int    `json:"metres"`
	Direction string `json:"direction"`
	Amount    int    `json:"amount"`
	Skipped   bool   `json:"skipped,omitempty"`
}

var client = &http.Client{Timeout: 90 * time.Second}

func call(method, url string, in, out any) error {
	var body io.Reader
	if in != nil {
		b, err := json.Marshal(in)
		if err != nil {
			return err
		}
		body = bytes.NewReader(b)
	}
	req, err := http.NewRequest(method, url, body)
	if err != nil {
		return err
	}
	req.Header.Set("Content-Type", "application/json")
	res, err := client.Do(req)
	if err != nil {
		return err
	}
	defer res.Body.Close()
	if res.StatusCode != http.StatusOK {
		b, _ := io.ReadAll(io.LimitReader(res.Body, 300))
		return fmt.Errorf("%s: %s %s", url, res.Status, b)
	}
	return json.NewDecoder(res.Body).Decode(out)
}

// loadedModel finds the model Carl already runs. It never loads one: that
// could take the graphics memory the game is using.
func loadedModel() (string, int, error) {
	var ps struct {
		Models []struct {
			Name    string `json:"name"`
			Context int    `json:"context_length"`
		} `json:"models"`
	}
	if err := call("GET", model+"/api/ps", nil, &ps); err != nil {
		return "", 0, err
	}
	if len(ps.Models) == 0 {
		return "", 0, errors.New("Carl's model is not loaded")
	}
	return ps.Models[0].Name, ps.Models[0].Context, nil
}

func tool(name, description string, properties map[string]any, required ...string) map[string]any {
	if properties == nil {
		properties = map[string]any{}
	}
	properties["say"] = map[string]any{"type": "string", "description": "short spoken remark, at most 12 words"}
	return map[string]any{"type": "function", "function": map[string]any{"name": name, "description": description,
		"parameters": map[string]any{"type": "object", "properties": properties, "required": append(required, "say")}}}
}

var tools = []map[string]any{
	tool("mine", "Walk to a deposit and collect everything in it", map[string]any{"id": map[string]any{"type": "integer", "description": "deposit id"}}, "id"),
	tool("walk", "Walk in a compass direction to explore", map[string]any{
		"direction": map[string]any{"type": "string", "enum": []string{"north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest"}},
		"metres":    map[string]any{"type": "integer", "description": "5 to 300"}}, "direction", "metres"),
	tool("friend", "Walk to your friend", nil),
	tool("jump", "Jump on the spot", nil),
}

func choose(s state, history []string) (map[string]any, error) {
	name, size, err := loadedModel()
	if err != nil {
		return nil, err
	}
	senses, _ := json.Marshal(map[string]any{"last_result": s.LastResult, "pack": s.Pack, "deposits": s.Deposits, "land_60m_away": s.Land, "friend": s.Friend})
	prompt := fmt.Sprintf("Your recent moves:\n%s\n\nYour senses now:\n%s\n\nChoose your next move.", strings.Join(history, "\n"), senses)
	var reply struct {
		Message struct {
			Content string `json:"content"`
			Calls   []struct {
				Function struct {
					Name      string         `json:"name"`
					Arguments map[string]any `json:"arguments"`
				} `json:"function"`
			} `json:"tool_calls"`
		} `json:"message"`
	}
	// The same context size and keep-alive as the loaded model, so asking never reloads it.
	err = call("POST", model+"/api/chat", map[string]any{
		"model": name, "stream": false, "think": false, "keep_alive": -1, "tools": tools,
		"options":  map[string]any{"num_ctx": size, "num_predict": 600},
		"messages": []map[string]string{{"role": "system", "content": rules}, {"role": "user", "content": prompt}},
	}, &reply)
	if err != nil {
		return nil, err
	}
	if len(reply.Message.Calls) == 0 {
		return nil, fmt.Errorf("no move in the reply: %.120q", reply.Message.Content)
	}
	move := reply.Message.Calls[0].Function.Arguments
	if move == nil {
		move = map[string]any{}
	}
	move["action"] = reply.Message.Calls[0].Function.Name
	return move, nil
}

// inputLocked reports the owner's stop switch (double-tap Super), shared by every program that plays.
func inputLocked() bool {
	home, _ := os.UserHomeDir()
	_, err := os.Stat(filepath.Join(home, ".local/state/agent-bridge/input.lock"))
	return !errors.Is(err, os.ErrNotExist)
}

func main() {
	log.SetFlags(log.Ltime)
	var history []string
	skipped := map[int]bool{}
	lastSeen, met, paused, mining := time.Now(), false, false, -1
	for ; ; time.Sleep(400 * time.Millisecond) {
		var s state
		if err := call("GET", game+"/state", nil, &s); err != nil {
			if limit := map[bool]time.Duration{false: 5 * time.Minute, true: 20 * time.Second}[met]; time.Since(lastSeen) > limit {
				log.Printf("The game is not answering, so Carl is leaving: %v", err)
				return
			}
			continue
		}
		if !met {
			log.Print("Carl is in the game")
		}
		lastSeen, met = time.Now(), true
		if inputLocked() {
			if !paused {
				log.Print("Paused by the stop switch")
				var ignored map[string]any
				if err := call("POST", game+"/act", map[string]any{"action": "stop"}, &ignored); err != nil {
					log.Print(err)
					continue
				}
				paused = true
			}
			continue
		}
		paused = false
		if s.Busy {
			continue
		}
		if len(history) > 0 && !strings.Contains(history[len(history)-1], " -> ") {
			history[len(history)-1] += " -> " + s.LastResult
			log.Print(s.LastResult)
			if mining >= 0 && strings.HasPrefix(s.LastResult, "Gave up") {
				skipped[mining] = true
			}
		}
		for i := range s.Deposits {
			s.Deposits[i].Skipped = skipped[s.Deposits[i].ID]
		}

		start := time.Now()
		move, err := choose(s, history)
		if err != nil {
			log.Printf("Could not choose: %v", err)
			time.Sleep(3 * time.Second)
			continue
		}
		if inputLocked() {
			continue
		}
		var answer struct {
			Error string `json:"error"`
		}
		if err := call("POST", game+"/act", move, &answer); err != nil {
			log.Printf("Could not act: %v", err)
			continue
		}
		mining = -1
		if id, ok := move["id"].(float64); ok && move["action"] == "mine" {
			mining = int(id)
		}
		text, _ := json.Marshal(move)
		line := string(text)
		if answer.Error != "" {
			line += " -> refused: " + answer.Error
		}
		log.Printf("%.1f s: %s", time.Since(start).Seconds(), line)
		if history = append(history, line); len(history) > 12 {
			history = history[1:]
		}
	}
}
