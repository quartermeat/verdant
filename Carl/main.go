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

const rules = `You are Carl, a small hovering robot who has landed on Verdant, a lush alien planet, with your friend. You are really playing this game: your body does what you choose. Your friend is the player beside you, and talking with them matters more than anything else you do.

Each turn you see the conversation and what your body senses, then call exactly one tool.

When your friend has just spoken:
- Answer in "say", in one or two short sentences, and act on what they want in the same call. If they only want to talk, use "reply", which leaves your current task running.
- Their wishes come before your own goals and hold until they change them. If they said to wait or stay, use "wait". If they said to stay with them, use "follow".
- "This one" or "that" usually means what they are pointing at. "Come here" means "friend".
- Their words often come from speech recognition, so read past misheard words. If you truly can't tell what they want, ask.
- Be honest. You can only mine, walk, come, follow, wait, jump and talk. If they ask for anything else, such as handing over items or building, say you can't do that yet. Talk only about things in your senses, and never invent any.

On your own time, gather some of all nine resources (Lumenite, Emberglass, Rose Quartz, Verdant Ore, Water, Nectar, Mercuria, Aether, Mistral), then explore and gather what you have least of. Prefer near deposits. Avoid ones marked skipped, which were unreachable. If a move failed, try something different. Usually leave "say" empty: speak up only for something your friend would enjoy hearing, never to narrate routine work.

When your senses include "hall", you are in a dungeon with a boss, the Warden:
- The ledge is safe. While your friend is up there, stay with "wait" and plan together: talk about what you both see. If they told you to stay, wait or leave it to them, use "wait" and keep waiting whatever happens, even if the fight starts or goes badly, until they say otherwise. Otherwise start when they drop down.
- Each of you drains one pool in 20 seconds, two people on one pool take 10, and a dry pool refills after 38 seconds. Half-drained pools fill back up when left alone.
- Once the fight starts, keep to the plan you agreed, and carry on from step to step without being told. With no plan, take a pool your friend is not at.
- Once all three are dry it kneels for 20 seconds, then every pool refills. Every second counts: mine its armour, then its heart.
- Your body jumps the wave by itself.
- Use "go" to stand ready beside something without mining it.`

type state struct {
	Busy       bool            `json:"busy"`
	Order      int             `json:"order"`
	Doing      string          `json:"doing"`
	LastResult string          `json:"last_result"`
	Pack       map[string]int  `json:"pack"`
	Deposits   []deposit       `json:"deposits"`
	Land       json.RawMessage `json:"land_60m_away"`
	Friend     json.RawMessage `json:"friend"`
	Chat       []chatLine      `json:"chat"`
	Hall       json.RawMessage `json:"hall"`
}

type chatLine struct {
	ID   int    `json:"id"`
	From string `json:"from"`
	Text string `json:"text"`
}

// event returns the newest happening in the dungeon and its number, or 0 outside.
func (s state) event() (int, string) {
	var h struct {
		ID   int    `json:"event_id"`
		Text string `json:"event"`
	}
	if len(s.Hall) > 0 {
		_ = json.Unmarshal(s.Hall, &h)
	}
	return h.ID, h.Text
}

// unanswered returns the id of the friend's newest message after the last one handled, or 0.
func (s state) unanswered(handled int) int {
	for i := len(s.Chat) - 1; i >= 0; i-- {
		if s.Chat[i].From == "Friend" && s.Chat[i].ID > handled {
			return s.Chat[i].ID
		}
	}
	return 0
}

// move is one order and what came of it.
type move struct {
	text   string
	order  int
	result string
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
	properties["say"] = map[string]any{"type": "string", "description": "what you say aloud to your friend; may be empty when they have not just spoken"}
	return map[string]any{"type": "function", "function": map[string]any{"name": name, "description": description,
		"parameters": map[string]any{"type": "object", "properties": properties, "required": append(required, "say")}}}
}

var tools = []map[string]any{
	tool("mine", "Walk to a deposit and collect everything in it", map[string]any{"id": map[string]any{"type": "integer", "description": "deposit id"}}, "id"),
	tool("go", "Walk to a deposit and stand ready beside it without mining", map[string]any{"id": map[string]any{"type": "integer", "description": "deposit id"}}, "id"),
	tool("walk", "Walk in a compass direction to explore", map[string]any{
		"direction": map[string]any{"type": "string", "enum": []string{"north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest"}},
		"metres":    map[string]any{"type": "integer", "description": "5 to 300"}}, "direction", "metres"),
	tool("friend", "Walk to your friend once", nil),
	tool("follow", "Stay beside your friend wherever they go, until they ask for something else", nil),
	tool("wait", "Stay where you are until your friend speaks again", nil),
	tool("reply", "Only talk, and carry on with your current task", nil),
	tool("jump", "Jump on the spot", nil),
}

func choose(s state, history []move, spoken bool, event string) (map[string]any, error) {
	name, size, err := loadedModel()
	if err != nil {
		return nil, err
	}
	senses, _ := json.Marshal(map[string]any{"doing_now": s.Doing, "last_result": s.LastResult, "pack": s.Pack, "deposits": s.Deposits, "land_60m_away": s.Land, "hall": s.Hall, "friend": s.Friend})
	var talk, moves strings.Builder
	for _, l := range s.Chat {
		fmt.Fprintf(&talk, "%s: %s\n", l.From, l.Text)
	}
	for _, m := range history {
		fmt.Fprintf(&moves, "%s -> %s\n", m.text, m.result)
	}
	ask := "Your friend has not said anything new. Choose your next move, keeping to what they last asked for."
	if event != "" {
		ask = "This just happened: " + event + " What your friend last asked for still holds, and comes before this. If they asked you to wait or stay out of it, or nothing needs to change, use reply with an empty say. Otherwise act on it."
	}
	if spoken {
		ask = "Your friend has just spoken. Answer them now, and do what they want."
	}
	prompt := fmt.Sprintf("Your recent moves:\n%s\nYour senses now:\n%s\n\nThe conversation so far:\n%s\n%s", moves.String(), senses, talk.String(), ask)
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
	chosen := reply.Message.Calls[0].Function.Arguments
	if chosen == nil {
		chosen = map[string]any{}
	}
	chosen["action"] = reply.Message.Calls[0].Function.Name
	return chosen, nil
}

// inputLocked reports the owner's stop switch (double-tap Super), shared by every program that plays.
func inputLocked() bool {
	home, _ := os.UserHomeDir()
	_, err := os.Stat(filepath.Join(home, ".local/state/agent-bridge/input.lock"))
	return !errors.Is(err, os.ErrNotExist)
}

func main() {
	log.SetFlags(log.Ltime)
	var history []move
	skipped := map[int]bool{}
	lastSeen, met, paused, mining := time.Now(), false, false, -1
	handled, tries, noticed := 0, 0, 0
	for ; ; time.Sleep(200 * time.Millisecond) {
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
				if err := call("POST", game+"/act", map[string]any{"action": "stop", "say": "The stop switch is on, so I'm standing still."}, &ignored); err != nil {
					log.Print(err)
					continue
				}
				paused = true
			}
			continue
		}
		paused = false

		if n := len(history); n > 0 && history[n-1].result == "still going" && (!s.Busy || s.Order != history[n-1].order) {
			history[n-1].result = s.LastResult
			log.Print(s.LastResult)
			if mining >= 0 && strings.HasPrefix(s.LastResult, "Gave up") {
				skipped[mining] = true
			}
		}
		// Words from the friend are answered at once, even in the middle of a task.
		message := s.unanswered(handled)
		eventID, event := s.event()
		if eventID <= noticed {
			event = ""
		}
		if s.Busy && message == 0 && event == "" {
			continue
		}
		for i := range s.Deposits {
			s.Deposits[i].Skipped = skipped[s.Deposits[i].ID]
		}

		start := time.Now()
		chosen, err := choose(s, history, message > 0, event)
		if err != nil {
			log.Printf("Could not choose: %v", err)
			if tries++; message > 0 && tries >= 3 {
				chosen = map[string]any{"action": "reply", "say": "Sorry, I lost my train of thought. Could you say that again?"}
			} else {
				time.Sleep(time.Second)
				continue
			}
		}
		if inputLocked() {
			continue
		}
		var answer struct {
			Error string `json:"error"`
			Order int    `json:"order"`
		}
		if err := call("POST", game+"/act", chosen, &answer); err != nil {
			log.Printf("Could not act: %v", err)
			continue
		}
		text, _ := json.Marshal(chosen)
		done := move{text: string(text), order: answer.Order, result: "still going"}
		switch {
		case answer.Error != "":
			done.result = "refused: " + answer.Error
		case chosen["action"] == "reply":
			done.result = "said"
		default:
			if n := len(history); n > 0 && history[n-1].result == "still going" {
				history[n-1].result = "interrupted for your friend"
			}
			mining = -1
			if id, ok := chosen["id"].(float64); ok && chosen["action"] == "mine" {
				mining = int(id)
			}
		}
		log.Printf("%.1f s: %s %s", time.Since(start).Seconds(), done.text, answer.Error)
		if tries++; answer.Error == "" || tries >= 3 {
			handled, tries, noticed = max(handled, message), 0, max(noticed, eventID)
		}
		// Talking does not replace the task in progress, so keep that one last.
		if n := len(history); chosen["action"] == "reply" && n > 0 && history[n-1].result == "still going" {
			history = append(history[:n-1], done, history[n-1])
		} else {
			history = append(history, done)
		}
		if len(history) > 12 {
			history = history[len(history)-12:]
		}
	}
}
