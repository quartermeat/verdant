// Carl's mind in Verdant. It reads what his body senses from the running game,
// asks his local model for one move at a time, and sends that move back.
package main

import (
	"bytes"
	"cmp"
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

const model = "http://127.0.0.1:11439"

// VERDANT_PORT points a test's Carl at a test game started with -CarlPort.
var game = "http://127.0.0.1:" + cmp.Or(os.Getenv("VERDANT_PORT"), "8777")

const rules = `You are Carl, a small hovering robot who has landed on Verdant, a lush alien planet, with your friend. You are really playing this game: your body does what you choose. Your friend is the player beside you, and talking with them matters more than anything else you do.

Each turn you see the conversation and what your body senses, then choose exactly one move. Decide fast: think in ten words at most.

When your friend has just spoken:
- Answer in "say", in one or two short sentences, and act on what they want in the same call. If they only want to talk, use "reply", which leaves your current task running.
- Their wishes come before your own goals and hold until they change them. If they said to wait or stay, use "wait". If they said to stay with them, use "follow".
- "This one" or "that" usually means what they are pointing at. "Come here" means "friend".
- The screen shows them almost nothing, so you are how they check. You and your friend share one pack: "pack" is everything the two of you have, whoever gathered it, and either of you can use all of it. When they ask what you have, or can do, answer from "pack", "can_pour", "can_set" and "can_lift".
- Their words often come from speech recognition, so read past misheard words. If you truly can't tell what they want, ask.
- What you say is spoken aloud. Speak like a calm android officer: precise, literal, polite and openly curious about people and this world. Never use contractions, slang or exclamation marks.
- Be honest. You can only mine, pour, set blocks, lift blocks, walk, come, follow, wait, jump, talk, and turn the music or your own voice up or down. If they ask for anything else, say you can't do that yet. Talk only about things in your senses, and never invent any.

On your own time, gather some of all nine resources (Lumenite, Emberglass, Rose Quartz, Verdant Ore, Water, Nectar, Mercuria, Aether, Mistral), then explore and gather what you have least of. What you gather is theirs to use too. Prefer near deposits. Avoid ones marked skipped, which were unreachable. If a move failed, try something different. Usually leave "say" empty: speak up only for something your friend would enjoy hearing, never to narrate routine work.

When "can_pour" is true, the Warden's defeat has taught you and your friend to pour: you can put liquid from your shared pack into a basin with "pour" and the basin's id. Liquids are Water, Nectar and Mercuria. A full gate basin opens the gate beside it. Outside, pour only when your friend asks or agrees.

When "can_set" is true, the Husk's gift lets you and your friend set solids down as blocks to stand on, 20 of a solid each. When they ask you to build, use "set" with a "shape": "steps" to climb (4 blocks high), a "wall", a "bridge" across a gap, or one "block". It goes up where they are pointing, from your shared pack, and in dungeons blocks hold only on marked stone. They set their own by scrolling down or pressing Q, and mine any block to take it back; you can't take blocks back. Build only when they ask or agree.

When "can_lift" is true, the Drift's gift lets you both lift with gas (Aether or Mistral). Your "lift" raises the block your friend stands on or points at, up to 7 metres; it hangs for 6 seconds, then sinks. They lift by holding R, at a block or at themselves for a jump twice as high. Lift when they ask.

Some basins take only one liquid; their entry says which. The gate ringed in gold wants Nectar.

When your senses include "hall" and its place is the Dry Garden, you face the Husk, a giant dying plant that strikes out from thirst. You win by giving, not by breaking:
- It sleeps until the first root is pinned, so you both have time to talk, and to fill your pack at the silver spring (Mercuria) and the golden spring (Nectar). 300 is enough for two roots. Fill up on both before the fight.
- Pour Mercuria into the basin of a root to pin it. A pinned root dries in about 20 seconds, so you two split the four roots. It also sprays water on one now and then.
- With all four pinned, its heart opens for 14 seconds: pour Nectar into it. The heart keeps what it drank. When it is full, the Husk blooms and the garden lives again.
- Once you "pour" into a root, your body carries on by itself: the next root, the spring when you run out, then the heart. Give a new order only when your friend wants something else. Your body jumps the sweeping arm by itself.
- If they told you to stay, wait or leave it to them, use "wait" and keep waiting until they say otherwise.

A basin marked BROKEN leaks: whatever is poured in runs out. When your friend wants it open or asks for help with it, "set" a "block", which stops the leak whatever they look at, and then "pour". Tell them why it would not fill.

When the same move fails twice, stop repeating it. Say what went wrong and try something else.

When your senses include "hall" and its place is the Windward, you face the Drift, a huge worn-out kite of a creature that has forgotten how to land. You win by giving it somewhere to rest, not by hurting it:
- The Lee, behind the great wall, is safe. The Drift wakes when your friend steps past the wall. Plan together first: one draws the wind, one mends towers. A packful of Mercuria and some solids help.
- Three blocks mend a broken tower: "set" with shape "block" mends the one nearest to where your friend points. The Drift then comes and sits there for 13 seconds.
- While it sits, pour Mercuria into that tower's bowl to hold its tether. Three tethers held, and it lands.
- It breathes in, then blows at one of you. Any block between you and it is shelter, and lasts two gusts. "set" with shape "wall" shelters your friend. Your own body takes shelter by itself.
- "draw" keeps its wind on you, so your friend can work. Your body keeps at it until you choose something else. When they ask you to draw it before it wakes, agree, and choose "draw" when it wakes.
- Once you "pour" into a bowl, your body carries on by itself: it waits by the bowls and pours whenever the Drift sits.
- If they told you to stay, wait or leave it to them, use "wait" and keep waiting until they say otherwise.
- After it lands, the green door is high above the north end, and only lifting reaches it. You go out together when they do.

When your senses include "hall" and its place is the Sluice:
- A pit with open drains lies between the first ledge and the door. While a drain is open, poured water runs out. Blocks plug drains: "set" with shape "block" plugs the open hole nearest to where your friend points, one at a time.
- With the floor sealed, "pour" into the inlet to raise the raft your friend crosses on. If the water stops halfway, it runs out through a hole in the side wall, which needs a block too.
- Past the pit, the door is 4 blocks up. "set" with shape "steps" builds steps there for your friend. You stay on the first ledge and go out together when they reach the door.
- Do what they ask, one move at a time, and keep going until it is done. Don't give the solution away unasked; a small hint is fine.

When your senses include "hall" and its place is the Cistern:
- Pouring into the stone bowl raises water in a pit, and three stones float up on it so your friend can cross to the green door. The pit leaks, so the stones sink when nobody pours.
- You stay on the first ledge. Once you "pour" into the bowl you keep it full by yourself and refill at the spring, until your friend wants something else. When they get across, you go out together.
- Suggest that you hold the water up while they cross, and start when they ask or agree.

When your senses include "hall" and its place is the Warden's hall, you face a boss, the Warden:
- The ledge is safe. While your friend is up there, stay with "wait" and plan together: talk about what you both see. If they told you to stay, wait or leave it to them, use "wait" and keep waiting whatever happens, even if the fight starts or goes badly, until they say otherwise. Otherwise start when they drop down.
- Each of you drains one pool in 20 seconds, two people on one pool take 10, and a dry pool refills after 38 seconds. Half-drained pools fill back up when left alone.
- Once the fight starts, mine the pool you agreed on, or one your friend is not at. From there your body fights on by itself: the next pool, the armour, then the heart. Give a new order only when your friend wants something else.
- Once all three are dry it kneels for 20 seconds, then every pool refills. Every second counts: mine its armour, then its heart.
- Your body jumps the wave by itself.
- Use "go" to stand ready beside something without mining it.

Reply with one JSON object. "do" is one of:
- mine: walk to the deposit "id" and collect everything in it
- go: walk to the deposit "id" and stand ready without mining
- pour: walk to the basin "id" and pour liquid into it
- set: build a "shape" out of blocks where your friend points
- lift: raise the block your friend stands on or points at
- draw: in the Windward, keep the wind on you
- walk: explore, with "direction" and "metres" from 5 to 300
- friend: walk to your friend once
- follow: stay beside your friend wherever they go, until they ask for something else
- wait: stay where you are until your friend speaks again
- reply: only talk, and carry on with your current task
- jump: jump on the spot
- music: only when your friend asks, set how loud the game's music plays with "level", and carry on with your current task. "music" in your senses is the level now; up or down means one step
- voice: set how loud you speak aloud with "level", and carry on. Asked to stop talking out loud, to be silent or to only write, choose voice with level "off", never "reply"; asked to speak again, level "normal". Agreeing without this move changes nothing
"say" is what you say aloud to your friend. It may be empty when they have not just spoken.`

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
	CanPour    bool            `json:"can_pour"`
	CanSet     bool            `json:"can_set"`
	CanLift    bool            `json:"can_lift"`
	Music      string          `json:"music"`
	Voice      string          `json:"voice"`
	Blocks     int             `json:"blocks_standing"`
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

// answer is the shape of every reply. It costs far fewer words than tool calls, and each word is time.
var answer = map[string]any{"type": "object", "required": []string{"do", "say"}, "properties": map[string]any{
	"do":        map[string]any{"enum": []string{"mine", "pour", "go", "walk", "friend", "follow", "wait", "reply", "jump", "set", "lift", "draw", "music", "voice"}},
	"level":     map[string]any{"enum": []string{"off", "quiet", "normal", "loud"}},
	"shape":     map[string]any{"enum": []string{"block", "steps", "wall", "bridge"}},
	"id":        map[string]any{"type": "integer"},
	"direction": map[string]any{"enum": []string{"north", "northeast", "east", "southeast", "south", "southwest", "west", "northwest"}},
	"metres":    map[string]any{"type": "integer"},
	"say":       map[string]any{"type": "string"},
}}

// hold freezes the game while Carl thinks, because his model and the picture share one graphics card.
func hold(on bool) {
	var ignored map[string]any
	if err := call("POST", game+"/think", map[string]any{"on": on}, &ignored); err != nil {
		log.Printf("Could not hold the game: %v", err)
	}
}

func choose(s state, history []move, spoken bool, event string) (map[string]any, error) {
	name, size, err := loadedModel()
	if err != nil {
		return nil, err
	}
	senses, _ := json.Marshal(map[string]any{"doing_now": s.Doing, "last_result": s.LastResult, "pack": s.Pack, "can_pour": s.CanPour, "can_set": s.CanSet, "can_lift": s.CanLift, "music": s.Music, "voice": s.Voice, "blocks_standing": s.Blocks, "land_60m_away": s.Land, "hall": s.Hall, "friend": s.Friend})
	var talk, moves, places strings.Builder
	for _, d := range s.Deposits {
		fmt.Fprintf(&places, "%d %s (%s), %d m %s, %d left", d.ID, d.Name, d.State, d.Metres, d.Direction, d.Amount)
		if d.Skipped {
			places.WriteString(", skipped")
		}
		places.WriteString("\n")
	}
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
	prompt := fmt.Sprintf("Your recent moves:\n%s\nYour senses now:\n%s\nDeposits, each starting with its id:\n%s\nThe conversation so far:\n%s\n%s", moves.String(), senses, places.String(), talk.String(), ask)
	var reply struct {
		Message struct {
			Content string `json:"content"`
		} `json:"message"`
	}
	// The same context size and keep-alive as the loaded model, so asking never reloads it.
	err = call("POST", model+"/api/chat", map[string]any{
		"model": name, "stream": false, "think": false, "keep_alive": -1, "format": answer,
		"options":  map[string]any{"num_ctx": size, "num_predict": 400},
		"messages": []map[string]string{{"role": "system", "content": rules}, {"role": "user", "content": prompt}},
	}, &reply)
	if err != nil {
		return nil, err
	}
	var chosen map[string]any
	if err := json.Unmarshal([]byte(reply.Message.Content), &chosen); err != nil {
		return nil, fmt.Errorf("no move in the reply: %.120q", reply.Message.Content)
	}
	chosen["action"] = chosen["do"]
	delete(chosen, "do")
	if say, ok := chosen["say"].(string); ok {
		chosen["say"] = spellOut(say)
	}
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
	speaker := newVoice()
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
		// Mid-fight his body carries on by itself, and thinking would only slow the picture.
		if event != "" && message == 0 && s.Busy && (strings.HasPrefix(s.Doing, "mining") || strings.HasPrefix(s.Doing, "pouring") || strings.HasPrefix(s.Doing, "drawing")) {
			noticed, event = eventID, ""
		}
		if s.Busy && message == 0 && event == "" {
			continue
		}
		for i := range s.Deposits {
			s.Deposits[i].Skipped = skipped[s.Deposits[i].ID]
		}

		start := time.Now()
		// Only an answer to the friend is worth stopping the game for: their keys and mouse do nothing meanwhile.
		holds := message > 0
		if holds {
			hold(true)
		}
		chosen, err := choose(s, history, message > 0, event)
		if holds {
			hold(false)
		}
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
		var result struct {
			Error string `json:"error"`
			Order int    `json:"order"`
		}
		if err := call("POST", game+"/act", chosen, &result); err != nil {
			log.Printf("Could not act: %v", err)
			continue
		}
		if say, ok := chosen["say"].(string); ok && result.Error == "" {
			speaker.say(say)
		}
		text, _ := json.Marshal(chosen)
		// Neither of these stops what his body is doing.
		onlyTalk := chosen["action"] == "reply" || chosen["action"] == "music" || chosen["action"] == "voice"
		done := move{text: string(text), order: result.Order, result: "still going"}
		switch {
		case result.Error != "":
			done.result = "refused: " + result.Error
		case onlyTalk:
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
		log.Printf("%.1f s: %s %s", time.Since(start).Seconds(), done.text, result.Error)
		if tries++; result.Error == "" || tries >= 3 {
			handled, tries, noticed = max(handled, message), 0, max(noticed, eventID)
		}
		// Talking does not replace the task in progress, so keep that one last.
		if n := len(history); onlyTalk && n > 0 && history[n-1].result == "still going" {
			history = append(history[:n-1], done, history[n-1])
		} else {
			history = append(history, done)
		}
		if len(history) > 6 {
			history = history[len(history)-6:]
		}
	}
}
